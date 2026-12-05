#include "chess_filters.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>

namespace chess_books {

namespace {

bool icontains(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(), needle.end(),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        }
    );
    return it != haystack.end();
}

bool istarts_with(std::string_view text, std::string_view prefix) noexcept {
    if (prefix.size() > text.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(text[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

std::optional<int> parse_int_opt(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    if (sv.empty()) return std::nullopt;
    if (sv.front() == '+') sv.remove_prefix(1);
    int val = 0;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec != std::errc() || ptr != sv.data() + sv.size()) return std::nullopt;
    return val;
}

std::uint8_t result_to_mask(std::string_view res) noexcept {
    if (res == "1-0") return RESULT_WHITE_WIN;
    if (res == "0-1") return RESULT_BLACK_WIN;
    if (res == "1/2-1/2") return RESULT_DRAW;
    return RESULT_UNKNOWN;
}

std::size_t next_pow2(std::size_t n) noexcept {
    std::size_t p = 1024;
    while (p < n) p <<= 1;
    return p;
}

inline std::size_t mix_slot(std::uint64_t h, std::size_t mask) noexcept {
    h ^= (h >> 33);
    return static_cast<std::size_t>(h) & mask;
}

}  // namespace

std::string_view filter_reason_to_string(FilterReason reason) noexcept {
    switch (reason) {
        case FilterReason::ACCEPTED:                       return "ACCEPTED";
        case FilterReason::REJECTED_ILLEGAL:               return "ILLEGAL_POSITION";
        case FilterReason::REJECTED_INVALID_WDL:           return "INVALID_WDL";
        case FilterReason::REJECTED_PIECE_COUNT:           return "PIECE_COUNT";
        case FilterReason::REJECTED_MATERIAL_IMBALANCE:    return "MATERIAL_IMBALANCE";
        case FilterReason::REJECTED_FULLMOVE_RANGE:        return "FULLMOVE_RANGE";
        case FilterReason::REJECTED_SIDE_TO_MOVE:          return "SIDE_TO_MOVE";
        case FilterReason::REJECTED_IN_CHECK:              return "IN_CHECK";
        case FilterReason::REJECTED_CHECKMATE:             return "CHECKMATE";
        case FilterReason::REJECTED_STALEMATE:             return "STALEMATE";
        case FilterReason::REJECTED_INSUFFICIENT_MATERIAL: return "INSUFFICIENT_MATERIAL";
        case FilterReason::REJECTED_FIFTY_MOVE_DRAW:       return "FIFTY_MOVE_DRAW";
        case FilterReason::REJECTED_MIN_LEGAL_MOVES:       return "MIN_LEGAL_MOVES";
        case FilterReason::REJECTED_EVAL_RANGE:            return "EVAL_RANGE";
        case FilterReason::REJECTED_DUPLICATE:             return "DUPLICATE";
        case FilterReason::REJECTED_ELO:                   return "ELO";
        case FilterReason::REJECTED_RESULT:                return "RESULT";
        case FilterReason::REJECTED_GAME_LENGTH:           return "GAME_LENGTH";
        case FilterReason::REJECTED_YEAR:                  return "YEAR";
        case FilterReason::REJECTED_TAG_MISMATCH:          return "TAG_MISMATCH";
        case FilterReason::REJECTED_TERMINATION:           return "TERMINATION";
    }
    return "UNKNOWN";
}

Result<void> PositionFilterConfig::validate() const {
    if (min_pieces < 2 || max_pieces > 32 || min_pieces > max_pieces) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "Piece count bounds must be between 2 and 32 with min <= max.");
    }
    if (max_material_imbalance < 0) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "max_material_imbalance cannot be negative.");
    }
    if (min_fullmove < 1 || min_fullmove > max_fullmove) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "Invalid fullmove range.");
    }
    if (min_legal_moves < 0) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "min_legal_moves cannot be negative.");
    }
    if (enable_eval_filter && min_eval_cp > max_eval_cp) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "Invalid eval centipawn range.");
    }
    return Result<void>::success();
}

PositionFilterConfig PositionFilterConfig::book_epd_preset() {
    PositionFilterConfig cfg;
    cfg.min_pieces = 14;
    cfg.max_pieces = 32;
    cfg.max_material_imbalance = 3;
    cfg.exclude_in_check = true;
    cfg.exclude_checkmate = true;
    cfg.exclude_stalemate = true;
    cfg.exclude_insufficient_material = true;
    cfg.min_legal_moves = 2;
    cfg.require_valid_c9_wdl = true;
    cfg.allowed_wdl = RESULT_ALL;
    return cfg;
}

Result<void> GameFilterConfig::validate() const {
    if (min_elo < 0 || min_elo > max_elo) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "Invalid Elo range.");
    }
    if (max_elo_diff < 0) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "max_elo_diff cannot be negative.");
    }
    if (min_plies > max_plies) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "Invalid ply range.");
    }
    if (min_year > max_year) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "Invalid year range.");
    }
    if (allowed_results == RESULT_NONE) {
        return make_error(ErrorCode::FILTER_INVALID_RULE, "allowed_results cannot be empty.");
    }
    return Result<void>::success();
}

GameFilterConfig GameFilterConfig::high_elo_preset(int min_elo) {
    GameFilterConfig cfg;
    cfg.min_elo = min_elo;
    cfg.require_both_elos = true;
    cfg.min_plies = 16;
    cfg.allowed_results = RESULT_WHITE_WIN | RESULT_BLACK_WIN | RESULT_DRAW;
    cfg.exclude_time_forfeit = true;
    return cfg;
}

PosSet::PosSet(std::size_t reserve_count, std::size_t max_entries)
    : max_entries_(max_entries) {
    if (reserve_count > 0) {
        const std::size_t cap = next_pow2(reserve_count * 2);
        table_.assign(cap, 0ULL);
        mask_ = cap - 1;
    }
}

void PosSet::rehash(std::size_t new_cap) {
    std::vector<std::uint64_t> next(new_cap, 0ULL);
    const std::size_t nmask = new_cap - 1;
    for (std::uint64_t h : table_) {
        if (h == 0ULL) continue;
        std::size_t slot = mix_slot(h, nmask);
        while (next[slot] != 0ULL) slot = (slot + 1) & nmask;
        next[slot] = h;
    }
    table_.swap(next);
    mask_ = nmask;
}

bool PosSet::insert_if_unique(std::uint64_t hash) {
    if (hash == 0ULL) {
        if (has_zero_) return false;
        if (max_entries_ > 0 && count_ >= max_entries_) { capped_ = true; return true; }
        has_zero_ = true;
        ++count_;
        return true;
    }

    if (table_.empty()) {
        table_.assign(1024, 0ULL);
        mask_ = 1023;
    }

    // grow at ~70% load
    if ((count_ + 1) * 10 >= table_.size() * 7) {
        rehash(table_.size() * 2);
    }

    std::size_t slot = mix_slot(hash, mask_);
    while (true) {
        const std::uint64_t cur = table_[slot];
        if (cur == hash) return false;
        if (cur == 0ULL) {
            if (max_entries_ > 0 && count_ >= max_entries_) {
                capped_ = true;
                return true;
            }
            table_[slot] = hash;
            ++count_;
            return true;
        }
        slot = (slot + 1) & mask_;
    }
}

bool PosSet::contains(std::uint64_t hash) const noexcept {
    if (hash == 0ULL) return has_zero_;
    if (table_.empty()) return false;
    std::size_t slot = mix_slot(hash, mask_);
    while (true) {
        const std::uint64_t cur = table_[slot];
        if (cur == hash) return true;
        if (cur == 0ULL) return false;
        slot = (slot + 1) & mask_;
    }
}

void PosSet::clear() {
    std::fill(table_.begin(), table_.end(), 0ULL);
    count_ = 0;
    has_zero_ = false;
    capped_ = false;
}

void FilterStats::record(FilterReason reason) noexcept {
    ++total_seen;
    switch (reason) {
        case FilterReason::ACCEPTED:                       ++total_accepted; break;
        case FilterReason::REJECTED_ILLEGAL:               ++rejected_illegal; break;
        case FilterReason::REJECTED_INVALID_WDL:           ++rejected_wdl; break;
        case FilterReason::REJECTED_PIECE_COUNT:           ++rejected_piece_count; break;
        case FilterReason::REJECTED_MATERIAL_IMBALANCE:    ++rejected_material; break;
        case FilterReason::REJECTED_FULLMOVE_RANGE:        ++rejected_fullmove; break;
        case FilterReason::REJECTED_SIDE_TO_MOVE:          ++rejected_side; break;
        case FilterReason::REJECTED_IN_CHECK:              ++rejected_check; break;
        case FilterReason::REJECTED_CHECKMATE:
        case FilterReason::REJECTED_STALEMATE:
        case FilterReason::REJECTED_INSUFFICIENT_MATERIAL:
        case FilterReason::REJECTED_FIFTY_MOVE_DRAW:
        case FilterReason::REJECTED_MIN_LEGAL_MOVES:       ++rejected_terminal; break;
        case FilterReason::REJECTED_EVAL_RANGE:            ++rejected_eval; break;
        case FilterReason::REJECTED_DUPLICATE:             ++rejected_duplicate; break;
        case FilterReason::REJECTED_ELO:                   ++rejected_elo; break;
        case FilterReason::REJECTED_RESULT:                ++rejected_result; break;
        case FilterReason::REJECTED_GAME_LENGTH:           ++rejected_length; break;
        case FilterReason::REJECTED_YEAR:
        case FilterReason::REJECTED_TAG_MISMATCH:
        case FilterReason::REJECTED_TERMINATION:           ++rejected_tag; break;
    }
}

void FilterStats::reset() noexcept {
    *this = FilterStats{};
}

void FilterStats::print_summary(std::string_view title, Writer& out) const {
    const std::uint64_t total_rejected = total_seen - total_accepted;
    const double keep_pct = total_seen > 0
        ? (100.0 * static_cast<double>(total_accepted) / static_cast<double>(total_seen))
        : 0.0;

    out.append_colored(ANSI::BOLD_CYAN, title);
    out.newline();
    out.append("  Processed : ");
    out.append_uint(total_seen);
    out.newline();
    out.append("  Accepted  : ");
    out.append_colored(ANSI::BOLD_GREEN, std::to_string(total_accepted));
    out.append(" (");
    out.append_double(keep_pct, 1);
    out.append("%)\n");
    out.append("  Rejected  : ");
    out.append_colored(total_rejected > 0 ? ANSI::BOLD_YELLOW : ANSI::DIM, std::to_string(total_rejected));
    out.newline();

    auto print_row = [&](std::string_view label, std::uint64_t n) {
        if (n == 0) return;
        out.append_colored(ANSI::DIM, "    - ");
        out.append(label);
        out.append(": ");
        out.append_uint(n);
        out.newline();
    };

    print_row("Illegal positions", rejected_illegal);
    print_row("Missing/invalid c9 WDL", rejected_wdl);
    print_row("Piece count", rejected_piece_count);
    print_row("Material imbalance", rejected_material);
    print_row("Fullmove range", rejected_fullmove);
    print_row("Side to move", rejected_side);
    print_row("In check", rejected_check);
    print_row("Terminal / draw / forced", rejected_terminal);
    print_row("Eval range", rejected_eval);
    print_row("Duplicates", rejected_duplicate);
    print_row("Elo filter", rejected_elo);
    print_row("Result filter", rejected_result);
    print_row("Game length", rejected_length);
    print_row("Tags / year / termination", rejected_tag);
    out.flush();
}

ChessFilter::ChessFilter(PositionFilterConfig pos_cfg, GameFilterConfig game_cfg)
    : pos_cfg_(std::move(pos_cfg)), game_cfg_(std::move(game_cfg)) {}

Result<void> ChessFilter::configure(PositionFilterConfig pos_cfg, GameFilterConfig game_cfg) {
    auto r1 = pos_cfg.validate();
    if (!r1) return r1;
    auto r2 = game_cfg.validate();
    if (!r2) return r2;
    pos_cfg_ = std::move(pos_cfg);
    game_cfg_ = std::move(game_cfg);
    return Result<void>::success();
}

FilterReason ChessFilter::evaluate_position(const Board& board,
                                            std::optional<int> eval_cp,
                                            PosSet* seen) {
    auto finish = [&](FilterReason r) {
        stats_.record(r);
        return r;
    };

    if (pos_cfg_.side_filter == SideFilter::WHITE_ONLY && board.side_to_move() != WHITE) {
        return finish(FilterReason::REJECTED_SIDE_TO_MOVE);
    }
    if (pos_cfg_.side_filter == SideFilter::BLACK_ONLY && board.side_to_move() != BLACK) {
        return finish(FilterReason::REJECTED_SIDE_TO_MOVE);
    }

    const int fm = static_cast<int>(board.fullmove_number());
    if (fm < pos_cfg_.min_fullmove || fm > pos_cfg_.max_fullmove) {
        return finish(FilterReason::REJECTED_FULLMOVE_RANGE);
    }

    const int pieces = board.total_piece_count();
    if (pieces < pos_cfg_.min_pieces || pieces > pos_cfg_.max_pieces) {
        return finish(FilterReason::REJECTED_PIECE_COUNT);
    }

    if (std::abs(board.material_balance()) > pos_cfg_.max_material_imbalance) {
        return finish(FilterReason::REJECTED_MATERIAL_IMBALANCE);
    }

    if (pos_cfg_.exclude_fifty_move_draw && board.is_fifty_move_draw()) {
        return finish(FilterReason::REJECTED_FIFTY_MOVE_DRAW);
    }
    if (pos_cfg_.exclude_insufficient_material && board.is_insufficient_material()) {
        return finish(FilterReason::REJECTED_INSUFFICIENT_MATERIAL);
    }

    if (pos_cfg_.enable_eval_filter) {
        if (eval_cp.has_value()) {
            if (*eval_cp < pos_cfg_.min_eval_cp || *eval_cp > pos_cfg_.max_eval_cp) {
                return finish(FilterReason::REJECTED_EVAL_RANGE);
            }
        } else if (pos_cfg_.require_eval_present) {
            return finish(FilterReason::REJECTED_EVAL_RANGE);
        }
    }

    const bool in_chk = board.in_check();
    if (pos_cfg_.exclude_in_check && in_chk) {
        return finish(FilterReason::REJECTED_IN_CHECK);
    }

    if (pos_cfg_.exclude_checkmate || pos_cfg_.exclude_stalemate || pos_cfg_.min_legal_moves > 0) {
        MoveList legal;
        generate_legal_moves(board, legal);
        if (legal.empty()) {
            if (in_chk && pos_cfg_.exclude_checkmate) return finish(FilterReason::REJECTED_CHECKMATE);
            if (!in_chk && pos_cfg_.exclude_stalemate) return finish(FilterReason::REJECTED_STALEMATE);
        }
        if (static_cast<int>(legal.size()) < pos_cfg_.min_legal_moves) {
            return finish(FilterReason::REJECTED_MIN_LEGAL_MOVES);
        }
    }

    if (seen != nullptr && !seen->insert_if_unique(board.hash())) {
        return finish(FilterReason::REJECTED_DUPLICATE);
    }

    return finish(FilterReason::ACCEPTED);
}

FilterReason ChessFilter::evaluate_epd_view(const EpdView& view,
                                            std::string_view effective_wdl,
                                            Board& scratch_board,
                                            PosSet* seen,
                                            bool sanitize_board) {
    if (pos_cfg_.require_valid_c9_wdl) {
        if (!is_valid_wdl(effective_wdl) || (pos_cfg_.allowed_wdl & result_to_mask(effective_wdl)) == 0) {
            stats_.record(FilterReason::REJECTED_INVALID_WDL);
            return FilterReason::REJECTED_INVALID_WDL;
        }
    }

    auto fen_res = scratch_board.set_fen(view.fen4);
    if (!fen_res) {
        stats_.record(FilterReason::REJECTED_ILLEGAL);
        return FilterReason::REJECTED_ILLEGAL;
    }

    if (sanitize_board) {
        scratch_board.sanitize_state();
    }

    return evaluate_position(scratch_board, view.ce, seen);
}

FilterReason ChessFilter::evaluate_epd(const EpdRecord& rec,
                                       Board& scratch_board,
                                       PosSet* seen) {
    EpdView view;
    view.fen4 = rec.fen4;
    view.wdl = rec.wdl;
    view.line_number = rec.line_number;
    if (rec.has_op("ce")) view.ce = parse_int_opt(rec.op("ce"));
    return evaluate_epd_view(view, rec.wdl, scratch_board, seen, false);
}

FilterReason ChessFilter::evaluate_game(const PgnGame& game) {
    auto finish = [&](FilterReason r) {
        stats_.record(r);
        return r;
    };

    if ((game_cfg_.allowed_results & result_to_mask(game.result)) == 0) {
        return finish(FilterReason::REJECTED_RESULT);
    }

    const std::size_t plies = game.san_moves.size();
    if (plies < game_cfg_.min_plies || plies > game_cfg_.max_plies) {
        return finish(FilterReason::REJECTED_GAME_LENGTH);
    }

    const auto w_elo = parse_int_opt(game.tag("WhiteElo"));
    const auto b_elo = parse_int_opt(game.tag("BlackElo"));
    if (game_cfg_.require_both_elos && (!w_elo.has_value() || !b_elo.has_value())) {
        return finish(FilterReason::REJECTED_ELO);
    }
    if (w_elo.has_value() && (*w_elo < game_cfg_.min_elo || *w_elo > game_cfg_.max_elo)) {
        return finish(FilterReason::REJECTED_ELO);
    }
    if (b_elo.has_value() && (*b_elo < game_cfg_.min_elo || *b_elo > game_cfg_.max_elo)) {
        return finish(FilterReason::REJECTED_ELO);
    }
    if (w_elo.has_value() && b_elo.has_value()) {
        if ((*w_elo + *b_elo) / 2 < game_cfg_.min_avg_elo ||
            std::abs(*w_elo - *b_elo) > game_cfg_.max_elo_diff) {
            return finish(FilterReason::REJECTED_ELO);
        }
    }

    if (game_cfg_.min_year > 0 || game_cfg_.max_year < 9999) {
        const std::string date = game.tag("Date");
        if (date.size() >= 4) {
            const auto yr = parse_int_opt(std::string_view(date).substr(0, 4));
            if (yr.has_value() && (*yr < game_cfg_.min_year || *yr > game_cfg_.max_year)) {
                return finish(FilterReason::REJECTED_YEAR);
            }
        }
    }

    if (!game_cfg_.eco_prefix.empty() && !istarts_with(game.tag("ECO"), game_cfg_.eco_prefix)) {
        return finish(FilterReason::REJECTED_TAG_MISMATCH);
    }
    if (!game_cfg_.event_contains.empty() && !icontains(game.tag("Event"), game_cfg_.event_contains)) {
        return finish(FilterReason::REJECTED_TAG_MISMATCH);
    }
    if (!game_cfg_.white_contains.empty() && !icontains(game.tag("White"), game_cfg_.white_contains)) {
        return finish(FilterReason::REJECTED_TAG_MISMATCH);
    }
    if (!game_cfg_.black_contains.empty() && !icontains(game.tag("Black"), game_cfg_.black_contains)) {
        return finish(FilterReason::REJECTED_TAG_MISMATCH);
    }

    if (game_cfg_.exclude_time_forfeit) {
        const std::string term = game.tag("Termination");
        if (icontains(term, "time") || icontains(term, "forfeit") || icontains(term, "abandoned")) {
            return finish(FilterReason::REJECTED_TERMINATION);
        }
    }

    return finish(FilterReason::ACCEPTED);
}

Result<std::pair<int, int>> parse_int_range(std::string_view spec) {
    const std::size_t colon = spec.find(':');
    if (colon == std::string_view::npos) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE,
                          "Expected '<min>:<max>' range, got '" + std::string(spec) + "'.",
                          std::string(spec),
                          "Example: '--eval -150:150' or '--ply 8:16'.");
    }
    const auto lo = parse_int_opt(spec.substr(0, colon));
    const auto hi = parse_int_opt(spec.substr(colon + 1));
    if (!lo.has_value() || !hi.has_value() || *lo > *hi) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE,
                          "Invalid bounds in range '" + std::string(spec) + "'.",
                          std::string(spec));
    }
    return std::make_pair(*lo, *hi);
}

}  // namespace chess_books