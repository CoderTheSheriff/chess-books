#include "movegen.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstring>
#include <sys/stat.h>

#if defined(__AVX2__) || defined(__SSE2__)
#include <immintrin.h>
#endif

namespace chess_books {

namespace {

// simd newline scan, falls back to memchr if no sse2/avx2
inline const char* find_newline(const char* p, std::size_t n) noexcept {
#if defined(__AVX2__)
    const __m256i nl = _mm256_set1_epi8('\n');
    while (n >= 32) {
        const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
        const unsigned mask = static_cast<unsigned>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(v, nl)));
        if (mask != 0) return p + std::countr_zero(mask);
        p += 32;
        n -= 32;
    }
#elif defined(__SSE2__)
    const __m128i nl = _mm_set1_epi8('\n');
    while (n >= 16) {
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        const unsigned mask = static_cast<unsigned>(_mm_movemask_epi8(_mm_cmpeq_epi8(v, nl)));
        if (mask != 0) return p + std::countr_zero(mask);
        p += 16;
        n -= 16;
    }
#endif
    return static_cast<const char*>(std::memchr(p, '\n', n));
}

char piece_type_to_san_char(PieceType pt) noexcept {
    switch (pt) {
        case KNIGHT: return 'N'; case BISHOP: return 'B'; case ROOK: return 'R';
        case QUEEN:  return 'Q'; case KING:   return 'K'; default:   return '\0';
    }
}

PieceType san_char_to_piece_type(char c) noexcept {
    switch (c) {
        case 'N': return KNIGHT; case 'B': return BISHOP; case 'R': return ROOK;
        case 'Q': return QUEEN;  case 'K': return KING;   default:  return PIECE_TYPE_NONE;
    }
}

bool is_result_token(std::string_view tok) noexcept {
    return tok == "1-0" || tok == "0-1" || tok == "1/2-1/2" || tok == "*";
}

bool looks_like_fen_board(std::string_view tok) noexcept {
    int slashes = 0;
    for (char c : tok) {
        if (c == '/') ++slashes;
    }
    return slashes == 7;
}

std::string_view trim_sv(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return sv;
}

std::optional<int> parse_int_sv(std::string_view sv) noexcept {
    sv = trim_sv(sv);
    if (sv.empty()) return std::nullopt;
    if (sv.front() == '+') sv.remove_prefix(1);
    int val = 0;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec != std::errc() || ptr != sv.data() + sv.size()) return std::nullopt;
    return val;
}

}  // namespace

void generate_legal_moves(const Board& board, MoveList& out) noexcept {
    out.clear();
    const Color us = board.side_to_move();
    const Color them = ~us;
    const Square ksq = board.king_square(us);
    if (ksq == SQ_NONE) return;

    const Bitboard us_occ = board.occupancy(us);
    const Bitboard them_occ = board.occupancy(them);
    const Bitboard all_occ = board.occupancy_all();
    const Bitboard empty = ~all_occ;
    const Bitboard occ_no_king = all_occ ^ (1ULL << ksq);

    Bitboard king_att = g_king_attacks[ksq] & ~us_occ;
    while (king_att) {
        const Square to = pop_lsb(king_att);
        if (!board.is_square_attacked_occ(to, them, occ_no_king)) {
            out.push(Move(ksq, to, KING, type_of(board.piece_on(to))));
        }
    }

    const Bitboard checkers = board.attackers_to(ksq, them, all_occ);
    const int num_checkers = popcount64(checkers);
    if (num_checkers >= 2) return;

    const Bitboard check_mask = (num_checkers == 1)
        ? (g_between[ksq][lsb(checkers)] | checkers)
        : ~0ULL;

    Bitboard pinned = 0;
    Bitboard pinners =
        (rook_attacks(ksq, them_occ) & (board.pieces(them, ROOK) | board.pieces(them, QUEEN))) |
        (bishop_attacks(ksq, them_occ) & (board.pieces(them, BISHOP) | board.pieces(them, QUEEN)));
    while (pinners) {
        const Square psq = pop_lsb(pinners);
        const Bitboard b = g_between[ksq][psq] & us_occ;
        if (popcount64(b) == 1) pinned |= b;
    }

    const std::uint8_t castling = board.castling_rights();
    if (num_checkers == 0) {
        if (us == WHITE && ksq == 4) {
            if ((castling & WK_CASTLE) && !(all_occ & ((1ULL << 5) | (1ULL << 6))) &&
                board.piece_on(7) == W_ROOK &&
                !board.is_square_attacked_occ(5, BLACK, all_occ) &&
                !board.is_square_attacked_occ(6, BLACK, all_occ)) {
                out.push(Move(4, 6, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_KS));
            }
            if ((castling & WQ_CASTLE) && !(all_occ & ((1ULL << 1) | (1ULL << 2) | (1ULL << 3))) &&
                board.piece_on(0) == W_ROOK &&
                !board.is_square_attacked_occ(3, BLACK, all_occ) &&
                !board.is_square_attacked_occ(2, BLACK, all_occ)) {
                out.push(Move(4, 2, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_QS));
            }
        } else if (us == BLACK && ksq == 60) {
            if ((castling & BK_CASTLE) && !(all_occ & ((1ULL << 61) | (1ULL << 62))) &&
                board.piece_on(63) == B_ROOK &&
                !board.is_square_attacked_occ(61, WHITE, all_occ) &&
                !board.is_square_attacked_occ(62, WHITE, all_occ)) {
                out.push(Move(60, 62, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_KS));
            }
            if ((castling & BQ_CASTLE) && !(all_occ & ((1ULL << 57) | (1ULL << 58) | (1ULL << 59))) &&
                board.piece_on(56) == B_ROOK &&
                !board.is_square_attacked_occ(59, WHITE, all_occ) &&
                !board.is_square_attacked_occ(58, WHITE, all_occ)) {
                out.push(Move(60, 58, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_QS));
            }
        }
    }

    const Square ep_sq = board.ep_square();
    Bitboard pawns = board.pieces(us, PAWN);
    const int push_delta = (us == WHITE) ? 8 : -8;
    const int start_rank = (us == WHITE) ? 1 : 6;
    const int promo_rank = (us == WHITE) ? 7 : 0;

    while (pawns) {
        const Square from = pop_lsb(pawns);
        const Bitboard from_bb = 1ULL << from;
        const Bitboard pin_mask = (pinned & from_bb) ? g_line[ksq][from] : ~0ULL;
        const Bitboard allowed = check_mask & pin_mask;

        const Square one_step = static_cast<Square>(static_cast<int>(from) + push_delta);
        if (empty & (1ULL << one_step)) {
            if (allowed & (1ULL << one_step)) {
                if (rank_of(one_step) == promo_rank) {
                    out.push(Move(from, one_step, PAWN, PIECE_TYPE_NONE, QUEEN));
                    out.push(Move(from, one_step, PAWN, PIECE_TYPE_NONE, ROOK));
                    out.push(Move(from, one_step, PAWN, PIECE_TYPE_NONE, BISHOP));
                    out.push(Move(from, one_step, PAWN, PIECE_TYPE_NONE, KNIGHT));
                } else {
                    out.push(Move(from, one_step, PAWN));
                }
            }
            if (rank_of(from) == start_rank) {
                const Square two_step = static_cast<Square>(static_cast<int>(one_step) + push_delta);
                if ((empty & (1ULL << two_step)) && (allowed & (1ULL << two_step))) {
                    out.push(Move(from, two_step, PAWN, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_DOUBLE_PUSH));
                }
            }
        }

        Bitboard caps = g_pawn_attacks[us][from] & them_occ & allowed;
        while (caps) {
            const Square to = pop_lsb(caps);
            const PieceType cap_pt = type_of(board.piece_on(to));
            if (rank_of(to) == promo_rank) {
                out.push(Move(from, to, PAWN, cap_pt, QUEEN));
                out.push(Move(from, to, PAWN, cap_pt, ROOK));
                out.push(Move(from, to, PAWN, cap_pt, BISHOP));
                out.push(Move(from, to, PAWN, cap_pt, KNIGHT));
            } else {
                out.push(Move(from, to, PAWN, cap_pt));
            }
        }

        // check horizontal pin on ep capture
        if (ep_sq != SQ_NONE && (g_pawn_attacks[us][from] & (1ULL << ep_sq))) {
            const Square cap_sq = static_cast<Square>(us == WHITE ? ep_sq - 8 : ep_sq + 8);
            const Bitboard occ_ep = (all_occ ^ from_bb ^ (1ULL << cap_sq)) | (1ULL << ep_sq);
            const Bitboard them_orth = board.pieces(them, ROOK) | board.pieces(them, QUEEN);
            const Bitboard them_diag = board.pieces(them, BISHOP) | board.pieces(them, QUEEN);
            const Bitboard them_pawns_after = board.pieces(them, PAWN) ^ (1ULL << cap_sq);
            const bool ep_in_check =
                (g_pawn_attacks[us][ksq] & them_pawns_after) ||
                (g_knight_attacks[ksq] & board.pieces(them, KNIGHT)) ||
                (rook_attacks(ksq, occ_ep) & them_orth) ||
                (bishop_attacks(ksq, occ_ep) & them_diag);
            if (!ep_in_check) {
                out.push(Move(from, ep_sq, PAWN, PAWN, PIECE_TYPE_NONE, MOVE_EN_PASSANT));
            }
        }
    }

    Bitboard knights = board.pieces(us, KNIGHT) & ~pinned;
    while (knights) {
        const Square from = pop_lsb(knights);
        Bitboard att = g_knight_attacks[from] & ~us_occ & check_mask;
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, KNIGHT, type_of(board.piece_on(to))));
        }
    }

    Bitboard bishops = board.pieces(us, BISHOP);
    while (bishops) {
        const Square from = pop_lsb(bishops);
        Bitboard att = bishop_attacks(from, all_occ) & ~us_occ & check_mask;
        if (pinned & (1ULL << from)) att &= g_line[ksq][from];
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, BISHOP, type_of(board.piece_on(to))));
        }
    }

    Bitboard rooks = board.pieces(us, ROOK);
    while (rooks) {
        const Square from = pop_lsb(rooks);
        Bitboard att = rook_attacks(from, all_occ) & ~us_occ & check_mask;
        if (pinned & (1ULL << from)) att &= g_line[ksq][from];
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, ROOK, type_of(board.piece_on(to))));
        }
    }

    Bitboard queens = board.pieces(us, QUEEN);
    while (queens) {
        const Square from = pop_lsb(queens);
        Bitboard att = queen_attacks(from, all_occ) & ~us_occ & check_mask;
        if (pinned & (1ULL << from)) att &= g_line[ksq][from];
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, QUEEN, type_of(board.piece_on(to))));
        }
    }
}

MoveList generate_legal_moves(const Board& board) noexcept {
    MoveList list;
    generate_legal_moves(board, list);
    return list;
}

bool is_checkmate(const Board& board) noexcept {
    if (!board.in_check()) return false;
    MoveList list;
    generate_legal_moves(board, list);
    return list.empty();
}

bool is_stalemate(const Board& board) noexcept {
    if (board.in_check()) return false;
    MoveList list;
    generate_legal_moves(board, list);
    return list.empty();
}

Result<Move> parse_san(const Board& board, std::string_view raw_san) {
    std::string_view san = trim_sv(raw_san);
    if (san.empty()) return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Empty SAN move.");

    while (!san.empty() &&
           (san.back() == '+' || san.back() == '#' || san.back() == '!' || san.back() == '?')) {
        san.remove_suffix(1);
    }
    if (san.empty()) return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Malformed SAN token.", std::string(raw_san));

    MoveList legal;
    generate_legal_moves(board, legal);

    if (san == "O-O" || san == "0-0" || san == "o-o") {
        for (const Move& m : legal) if (m.flag() == MOVE_CASTLE_KS) return m;
        return make_error(ErrorCode::SAN_ILLEGAL_MOVE, "Kingside castling is not legal here.", board.to_fen());
    }
    if (san == "O-O-O" || san == "0-0-0" || san == "o-o-o") {
        for (const Move& m : legal) if (m.flag() == MOVE_CASTLE_QS) return m;
        return make_error(ErrorCode::SAN_ILLEGAL_MOVE, "Queenside castling is not legal here.", board.to_fen());
    }

    std::size_t pos = 0;
    PieceType pt = PAWN;
    const PieceType parsed_pt = san_char_to_piece_type(san[0]);
    if (parsed_pt != PIECE_TYPE_NONE) { pt = parsed_pt; pos = 1; }

    PieceType promo = PIECE_TYPE_NONE;
    std::size_t end = san.size();
    if (end >= pos + 2 && san[end - 2] == '=') {
        promo = san_char_to_piece_type(static_cast<char>(std::toupper(static_cast<unsigned char>(san[end - 1]))));
        if (promo == PIECE_TYPE_NONE || promo == KING) {
            return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Invalid promotion in SAN '" + std::string(raw_san) + "'.", std::string(raw_san));
        }
        end -= 2;
    } else if (pt == PAWN && end >= pos + 3 &&
               (san[end - 1] == 'Q' || san[end - 1] == 'R' || san[end - 1] == 'B' || san[end - 1] == 'N')) {
        promo = san_char_to_piece_type(san[end - 1]);
        end -= 1;
    }

    if (end >= pos + 4 && san.substr(end - 4, 4) == "e.p.") end -= 4;
    if (end < pos + 2) return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Missing destination square in SAN '" + std::string(raw_san) + "'.", std::string(raw_san));

    const char df = san[end - 2], dr = san[end - 1];
    if (df < 'a' || df > 'h' || dr < '1' || dr > '8') {
        return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Invalid destination square in SAN '" + std::string(raw_san) + "'.", std::string(raw_san));
    }
    const Square dest_sq = make_square(df - 'a', dr - '1');
    end -= 2;

    bool explicit_capture = false;
    if (end > pos && (san[end - 1] == 'x' || san[end - 1] == ':')) { explicit_capture = true; --end; }

    int disambig_file = -1, disambig_rank = -1;
    for (std::size_t k = pos; k < end; ++k) {
        const char ch = san[k];
        if (ch >= 'a' && ch <= 'h' && disambig_file == -1) disambig_file = ch - 'a';
        else if (ch >= '1' && ch <= '8' && disambig_rank == -1) disambig_rank = ch - '1';
        else return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Bad disambiguation in SAN '" + std::string(raw_san) + "'.", std::string(raw_san));
    }

    Move matched{};
    int match_count = 0;
    for (const Move& m : legal) {
        if (m.moved() != pt || m.to() != dest_sq || m.promotion() != promo) continue;
        if (disambig_file != -1 && file_of(m.from()) != disambig_file) continue;
        if (disambig_rank != -1 && rank_of(m.from()) != disambig_rank) continue;
        if (explicit_capture && !m.is_capture()) continue;
        matched = m;
        ++match_count;
    }

    if (match_count == 1) return matched;
    if (match_count > 1) {
        return make_error(ErrorCode::SAN_AMBIGUOUS_MOVE,
                          "Ambiguous SAN '" + std::string(raw_san) + "' matches " + std::to_string(match_count) + " legal moves.",
                          board.to_fen());
    }
    return make_error(ErrorCode::SAN_NO_LEGAL_MOVE, "No legal move matches SAN '" + std::string(raw_san) + "'.", board.to_fen());
}

std::string move_to_san(Board& board, Move m) {
    if (m.is_null()) return {};

    std::string san;
    if (m.flag() == MOVE_CASTLE_KS) {
        san = "O-O";
    } else if (m.flag() == MOVE_CASTLE_QS) {
        san = "O-O-O";
    } else {
        const PieceType pt = m.moved();
        if (pt != PAWN) {
            san.push_back(piece_type_to_san_char(pt));
            MoveList legal;
            generate_legal_moves(board, legal);
            bool need_disambig = false, same_file = false, same_rank = false;
            for (const Move& other : legal) {
                if (other == m) continue;
                if (other.moved() == pt && other.to() == m.to()) {
                    need_disambig = true;
                    if (file_of(other.from()) == file_of(m.from())) same_file = true;
                    if (rank_of(other.from()) == rank_of(m.from())) same_rank = true;
                }
            }
            if (need_disambig) {
                if (!same_file) san.push_back(static_cast<char>('a' + file_of(m.from())));
                else if (!same_rank) san.push_back(static_cast<char>('1' + rank_of(m.from())));
                else {
                    san.push_back(static_cast<char>('a' + file_of(m.from())));
                    san.push_back(static_cast<char>('1' + rank_of(m.from())));
                }
            }
        } else if (m.is_capture()) {
            san.push_back(static_cast<char>('a' + file_of(m.from())));
        }

        if (m.is_capture()) san.push_back('x');
        san.push_back(static_cast<char>('a' + file_of(m.to())));
        san.push_back(static_cast<char>('1' + rank_of(m.to())));

        if (m.is_promotion()) {
            san.push_back('=');
            san.push_back(piece_type_to_san_char(m.promotion()));
        }
    }

    StateUndo undo;
    board.make_move(m, undo);
    if (board.in_check()) {
        MoveList replies;
        generate_legal_moves(board, replies);
        san.push_back(replies.empty() ? '#' : '+');
    }
    board.unmake_move(m, undo);

    return san;
}

Result<Move> parse_uci(const Board& board, std::string_view uci) {
    uci = trim_sv(uci);
    if (uci.size() < 4 || uci.size() > 5 ||
        uci[0] < 'a' || uci[0] > 'h' || uci[1] < '1' || uci[1] > '8' ||
        uci[2] < 'a' || uci[2] > 'h' || uci[3] < '1' || uci[3] > '8') {
        return make_error(ErrorCode::UCI_INVALID_MOVE, "Invalid UCI move '" + std::string(uci) + "'.");
    }

    const Square from = make_square(uci[0] - 'a', uci[1] - '1');
    const Square to = make_square(uci[2] - 'a', uci[3] - '1');
    PieceType promo = PIECE_TYPE_NONE;
    if (uci.size() == 5) {
        promo = san_char_to_piece_type(static_cast<char>(std::toupper(static_cast<unsigned char>(uci[4]))));
        if (promo == PIECE_TYPE_NONE || promo == KING) {
            return make_error(ErrorCode::UCI_INVALID_MOVE, "Invalid promotion in UCI '" + std::string(uci) + "'.");
        }
    }

    MoveList legal;
    generate_legal_moves(board, legal);
    for (const Move& m : legal) {
        if (m.from() == from && m.to() == to && m.promotion() == promo) return m;
    }
    return make_error(ErrorCode::UCI_INVALID_MOVE, "Illegal UCI move '" + std::string(uci) + "'.", board.to_fen());
}

Result<Move> play_san_move(Board& board, std::string_view san) {
    auto res = parse_san(board, san);
    if (!res) return res.error();
    StateUndo undo;
    board.make_move(res.value(), undo);
    return res.value();
}

Result<std::vector<Move>> play_san_sequence(Board& board, const std::vector<std::string>& sans) {
    std::vector<Move> out;
    out.reserve(sans.size());
    StateUndo undo;
    for (std::size_t i = 0; i < sans.size(); ++i) {
        auto res = parse_san(board, sans[i]);
        if (!res) {
            ErrorInfo err = res.error();
            err.message += " (ply " + std::to_string(i + 1) + ")";
            return err;
        }
        board.make_move(res.value(), undo);
        out.push_back(res.value());
    }
    return out;
}

Result<Board> validate_fen_position(std::string_view fen) {
    Board b;
    auto res = b.set_fen(fen);
    if (!res) return res.error();
    return b;
}

std::uint64_t perft(Board& board, int depth) {
    if (depth <= 0) return 1;
    MoveList moves;
    generate_legal_moves(board, moves);
    if (depth == 1) return moves.size();

    std::uint64_t nodes = 0;
    StateUndo undo;
    for (std::size_t i = 0; i < moves.size(); ++i) {
        board.make_move(moves[i], undo);
        nodes += perft(board, depth - 1);
        board.unmake_move(moves[i], undo);
    }
    return nodes;
}

int run_perft_benchmark(int depth, std::string_view fen, Writer& out) {
    Board b;
    auto res = b.set_fen(fen);
    if (!res) {
        print_error(res.error());
        return 1;
    }

    const auto t0 = std::chrono::steady_clock::now();
    const std::uint64_t nodes = perft(b, depth);
    const auto t1 = std::chrono::steady_clock::now();
    const double secs = std::chrono::duration<double>(t1 - t0).count();
    const double mnps = secs > 0.0 ? (static_cast<double>(nodes) / (secs * 1e6)) : 0.0;

    out.append_colored(ANSI::BOLD_CYAN, "Perft(");
    out.append_int(depth);
    out.append_colored(ANSI::BOLD_CYAN, "): ");
    out.append_colored(ANSI::BOLD_GREEN, std::to_string(nodes));
    out.append(" nodes in ");
    out.append_double(secs * 1000.0, 2);
    out.append(" ms (");
    out.append_double(mnps, 2);
    out.append(" Mnps)\n");
    out.flush();
    return 0;
}

FileReader::~FileReader() {
    close();
}

void FileReader::close() noexcept {
    if (file_ != nullptr) { std::fclose(file_); file_ = nullptr; }
    memory_mode_ = false;
    stripped_bom_ = false;
    memory_view_ = {};
    memory_offset_ = 0;
    head_ = 0;
    tail_ = 0;
    hit_eof_ = true;
}

Result<void> FileReader::open_file(std::string_view path, std::size_t chunk_size, bool allow_binary) {
    close();
    file_path_ = std::string(path);

    struct stat st{};
    if (::stat(file_path_.c_str(), &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            return make_error(ErrorCode::IO_IS_DIRECTORY, "Path '" + file_path_ + "' is a directory.", file_path_);
        }
        total_bytes_ = st.st_size > 0 ? static_cast<std::uint64_t>(st.st_size) : 0;
    } else {
        const int err = errno;
        if (err == ENOENT) {
            return make_error(ErrorCode::IO_FILE_NOT_FOUND, "File not found: '" + file_path_ + "'.", file_path_);
        }
        if (err == EACCES || err == EPERM) {
            return make_error(ErrorCode::IO_PERMISSION_DENIED, "Permission denied reading '" + file_path_ + "'.", file_path_);
        }
        total_bytes_ = 0;
    }

    file_ = std::fopen(file_path_.c_str(), "rb");
    if (!file_) {
        const int err = errno;
        if (err == EACCES || err == EPERM) {
            return make_error(ErrorCode::IO_PERMISSION_DENIED, "Permission denied reading '" + file_path_ + "'.", file_path_);
        }
        return make_error(ErrorCode::IO_OPEN_FAILED, "Could not open file '" + file_path_ + "'.", file_path_);
    }

    buffer_.resize(std::max<std::size_t>(chunk_size, 64));
    head_ = 0;
    tail_ = 0;
    hit_eof_ = false;
    stripped_bom_ = false;
    bytes_read_ = 0;
    line_number_ = 1;
    column_number_ = 0;

    // sniff first chunk for binary/nul bytes
    if (!allow_binary && refill()) {
        const std::size_t check_n = std::min<std::size_t>(tail_, 4096);
        if (std::memchr(buffer_.data(), '\0', check_n) != nullptr) {
            close();
            return make_error(ErrorCode::IO_BINARY_FILE,
                              "File '" + file_path_ + "' appears to be binary (contains NUL bytes).",
                              file_path_);
        }
    }

    return Result<void>::success();
}

void FileReader::open_memory(std::string_view data,
                             std::string_view virtual_name,
                             std::size_t chunk_size) {
    close();
    memory_mode_ = true;
    stripped_bom_ = false;
    memory_view_ = data;
    memory_offset_ = 0;
    file_path_ = std::string(virtual_name);
    total_bytes_ = data.size();
    buffer_.resize(std::max<std::size_t>(chunk_size, 64));
    head_ = 0;
    tail_ = 0;
    hit_eof_ = false;
    bytes_read_ = 0;
    line_number_ = 1;
    column_number_ = 0;
}

bool FileReader::refill() {
    if (hit_eof_) return false;
    head_ = 0;
    tail_ = 0;

    if (memory_mode_) {
        if (memory_offset_ >= memory_view_.size()) { hit_eof_ = true; return false; }
        const std::size_t avail = std::min(buffer_.size(), memory_view_.size() - memory_offset_);
        std::memcpy(buffer_.data(), memory_view_.data() + memory_offset_, avail);
        memory_offset_ += avail;
        tail_ = avail;
        return tail_ > 0;
    }

    if (!file_) { hit_eof_ = true; return false; }
    tail_ = std::fread(buffer_.data(), 1, buffer_.size(), file_);
    if (tail_ == 0) { hit_eof_ = true; return false; }
    return true;
}

bool FileReader::eof() const noexcept {
    return head_ >= tail_ && hit_eof_;
}

int FileReader::peek_char() {
    if (head_ >= tail_ && !refill()) return -1;
    return static_cast<unsigned char>(buffer_[head_]);
}

int FileReader::get_char() {
    if (head_ >= tail_ && !refill()) return -1;
    const unsigned char c = static_cast<unsigned char>(buffer_[head_++]);
    ++bytes_read_;
    if (c == '\n') { ++line_number_; column_number_ = 0; }
    else ++column_number_;
    return static_cast<int>(c);
}

bool FileReader::next_line(std::string& out_line) {
    out_line.clear();
    bool got_any = false;

    while (true) {
        if (head_ >= tail_ && !refill()) break;
        const char* start = buffer_.data() + head_;
        const std::size_t rem = tail_ - head_;
        const char* nl = find_newline(start, rem);
        if (nl != nullptr) {
            const std::size_t len = static_cast<std::size_t>(nl - start);
            out_line.append(start, len);
            head_ += len + 1;
            bytes_read_ += len + 1;
            ++line_number_;
            column_number_ = 0;
            got_any = true;
            break;
        } else {
            out_line.append(start, rem);
            head_ = tail_;
            bytes_read_ += rem;
            column_number_ += static_cast<std::uint32_t>(rem);
            got_any = true;
        }
    }

    // strip utf-8 bom on first line
    if (!stripped_bom_ && got_any) {
        stripped_bom_ = true;
        if (out_line.size() >= 3 &&
            static_cast<unsigned char>(out_line[0]) == 0xEF &&
            static_cast<unsigned char>(out_line[1]) == 0xBB &&
            static_cast<unsigned char>(out_line[2]) == 0xBF) {
            out_line.erase(0, 3);
        }
    }

    if (!out_line.empty() && out_line.back() == '\r') out_line.pop_back();
    return got_any;
}

void PgnGame::clear() {
    tags.clear();
    san_moves.clear();
    result.clear();
    starting_fen.clear();
    start_line = 0;
}

std::string PgnGame::tag(std::string_view key, std::string_view fallback) const {
    auto it = tags.find(std::string(key));
    return it == tags.end() ? std::string(fallback) : it->second;
}

void PgnParser::skip_ws_and_bom() {
    while (true) {
        const int c = reader_.peek_char();
        if (c == -1) return;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            (void)reader_.get_char();
        } else if (c == 0xEF) {
            (void)reader_.get_char();
            if (reader_.peek_char() == 0xBB) (void)reader_.get_char();
            if (reader_.peek_char() == 0xBF) (void)reader_.get_char();
        } else {
            return;
        }
    }
}

void PgnParser::skip_line_comment() {
    while (true) {
        const int c = reader_.get_char();
        if (c == -1 || c == '\n') break;
    }
}

Result<void> PgnParser::skip_brace_comment() {
    const std::uint64_t open_line = reader_.line_number();
    (void)reader_.get_char();
    while (true) {
        const int c = reader_.get_char();
        if (c == -1) {
            return make_error(ErrorCode::PGN_UNCLOSED_COMMENT, "Unclosed PGN comment '{'.",
                              {}, {}, reader_.file_path(), open_line);
        }
        if (c == '}') return Result<void>::success();
    }
}

Result<void> PgnParser::skip_variation() {
    const std::uint64_t open_line = reader_.line_number();
    int depth = 0;
    while (true) {
        const int c = reader_.peek_char();
        if (c == -1) {
            return make_error(ErrorCode::PGN_UNCLOSED_VARIATION, "Unclosed PGN variation '('.",
                              {}, {}, reader_.file_path(), open_line);
        }
        if (c == '{') { auto r = skip_brace_comment(); if (!r) return r; }
        else if (c == ';') skip_line_comment();
        else if (c == '(') { (void)reader_.get_char(); ++depth; }
        else if (c == ')') { (void)reader_.get_char(); if (--depth == 0) return Result<void>::success(); }
        else (void)reader_.get_char();
    }
}

// lenient bracket parser: grabs FEN / Result / standard tags, ignores malformed junk
void PgnParser::parse_tag_pair(PgnGame& game) {
    (void)reader_.get_char();  // consume '['

    std::string raw;
    bool in_quotes = false;
    while (true) {
        const int c = reader_.get_char();
        if (c == -1 || c == '\n') break;
        if (c == '\\' && in_quotes) {
            const int nxt = reader_.get_char();
            if (nxt != -1) raw.push_back(static_cast<char>(nxt));
            continue;
        }
        if (c == '"') {
            in_quotes = !in_quotes;
            raw.push_back('"');
            continue;
        }
        if (c == ']' && !in_quotes) break;
        raw.push_back(static_cast<char>(c));
    }

    const std::string_view sv = trim_sv(raw);
    if (sv.empty()) return;

    const std::size_t q1 = sv.find('"');
    const std::size_t q2 = (q1 != std::string_view::npos) ? sv.rfind('"') : std::string_view::npos;
    if (q1 != std::string_view::npos && q2 > q1) {
        const std::string_view key = trim_sv(sv.substr(0, q1));
        const std::string_view val = sv.substr(q1 + 1, q2 - q1 - 1);
        if (!key.empty()) {
            if (key == "FEN" || key == "fen") {
                game.starting_fen = std::string(val);
            }
            game.tags[std::string(key)] = std::string(val);
            return;
        }
    }

    // fallback: raw fen inside brackets like [rnbqkbnr/... w KQkq - 0 1]
    const std::size_t sp = sv.find(' ');
    if (sp != std::string_view::npos && looks_like_fen_board(sv.substr(0, sp))) {
        game.starting_fen = std::string(sv);
    }
}

Result<bool> PgnParser::next_game(PgnGame& out_game) {
    out_game.clear();

    while (true) {
        skip_ws_and_bom();
        const int c = reader_.peek_char();
        if (c == -1) return false;
        if (c == ';' || c == '%') { skip_line_comment(); continue; }
        if (c == '{') { auto r = skip_brace_comment(); if (!r) return r.error(); continue; }
        break;
    }

    out_game.start_line = reader_.line_number();

    // read any header tags if present (optional)
    while (true) {
        skip_ws_and_bom();
        if (reader_.peek_char() == '[') {
            parse_tag_pair(out_game);
        } else {
            break;
        }
    }

    std::string token;
    while (true) {
        skip_ws_and_bom();
        const int c = reader_.peek_char();
        if (c == -1 || c == '[') break;
        if (c == '{') { auto r = skip_brace_comment(); if (!r) return r.error(); continue; }
        if (c == ';') { skip_line_comment(); continue; }
        if (c == '(') { auto r = skip_variation(); if (!r) return r.error(); continue; }
        if (c == '$') {
            (void)reader_.get_char();
            while (std::isdigit(reader_.peek_char())) (void)reader_.get_char();
            continue;
        }

        token.clear();
        while (true) {
            const int ch = reader_.peek_char();
            if (ch == -1 || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' ||
                ch == '{' || ch == '}' || ch == '(' || ch == ')' || ch == ';' || ch == '[') {
                break;
            }
            token.push_back(static_cast<char>(reader_.get_char()));
        }

        if (token.empty()) {
            // skip stray closing brace/paren instead of dying
            (void)reader_.get_char();
            continue;
        }

        if (is_result_token(token)) {
            out_game.result = token;
            break;
        }

        // standalone fen string in movetext (no brackets)
        if (out_game.san_moves.empty() && out_game.starting_fen.empty() && looks_like_fen_board(token)) {
            std::string fen = token;
            // grab remaining 3 fen fields on same line
            for (int f = 0; f < 3; ++f) {
                while (reader_.peek_char() == ' ' || reader_.peek_char() == '\t') (void)reader_.get_char();
                std::string part;
                while (true) {
                    const int ch = reader_.peek_char();
                    if (ch == -1 || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') break;
                    part.push_back(static_cast<char>(reader_.get_char()));
                }
                if (part.empty()) break;
                fen.push_back(' ');
                fen += part;
            }
            out_game.starting_fen = std::move(fen);
            continue;
        }

        const std::size_t dot_pos = token.find_last_of('.');
        if (dot_pos != std::string::npos) {
            std::string_view after = std::string_view(token).substr(dot_pos + 1);
            if (after.empty()) continue;
            if (is_result_token(after)) { out_game.result = std::string(after); break; }
            out_game.san_moves.emplace_back(after);
            continue;
        }

        bool all_digits = true;
        for (unsigned char ch : token) {
            if (!std::isdigit(ch)) { all_digits = false; break; }
        }
        if (all_digits) continue;

        out_game.san_moves.push_back(token);
    }

    if (out_game.result.empty()) out_game.result = out_game.tag("Result", "*");
    return !out_game.tags.empty() || !out_game.san_moves.empty() || !out_game.starting_fen.empty() || !out_game.result.empty();
}

Result<std::vector<Move>> PgnParser::replay_game(const PgnGame& game,
                                                 Board& out_final_board,
                                                 std::string_view file_path) {
    if (!game.starting_fen.empty()) {
        auto fen_res = out_final_board.set_fen(game.starting_fen);
        if (!fen_res) {
            ErrorInfo err = fen_res.error();
            err.file_path = std::string(file_path);
            err.line = game.start_line;
            return err;
        }
    } else {
        out_final_board.reset();
    }

    auto res = play_san_sequence(out_final_board, game.san_moves);
    if (!res) {
        ErrorInfo err = res.error();
        err.file_path = std::string(file_path);
        err.line = game.start_line;
        return err;
    }
    return res;
}

bool EpdRecord::has_op(std::string_view key) const {
    return ops.find(std::string(key)) != ops.end();
}

std::string EpdRecord::op(std::string_view key, std::string_view fallback) const {
    auto it = ops.find(std::string(key));
    return it == ops.end() ? std::string(fallback) : it->second;
}

Result<EpdView> EpdParser::parse_line_view(std::string_view line,
                                           std::string_view file_path,
                                           std::uint64_t line_num) {
    line = trim_sv(line);
    if (line.empty()) {
        return make_error(ErrorCode::EPD_INVALID_SYNTAX, "Empty EPD line.", {}, {}, std::string(file_path), line_num);
    }

    std::size_t idx = 0, fen4_end = 0;
    int field_count = 0;
    while (idx < line.size() && field_count < 4) {
        while (idx < line.size() && std::isspace(static_cast<unsigned char>(line[idx]))) ++idx;
        if (idx >= line.size()) break;
        while (idx < line.size() && !std::isspace(static_cast<unsigned char>(line[idx]))) ++idx;
        ++field_count;
        fen4_end = idx;
    }

    if (field_count < 4) {
        return make_error(ErrorCode::FEN_INVALID_FORMAT, "EPD line has fewer than 4 FEN fields.",
                          std::string(line), {}, std::string(file_path), line_num);
    }

    EpdView view;
    view.fen4 = line.substr(0, fen4_end);
    view.line_number = line_num;

    std::string_view rest = trim_sv(line.substr(fen4_end));
    while (!rest.empty()) {
        bool in_quotes = false;
        std::size_t semi = std::string_view::npos;
        for (std::size_t k = 0; k < rest.size(); ++k) {
            if (rest[k] == '"' && (k == 0 || rest[k - 1] != '\\')) in_quotes = !in_quotes;
            else if (rest[k] == ';' && !in_quotes) { semi = k; break; }
        }

        std::string_view stmt = trim_sv(semi == std::string_view::npos ? rest : rest.substr(0, semi));
        if (!stmt.empty()) {
            // bare wdl token at end of fen line
            if (is_valid_wdl(stmt)) {
                if (view.wdl.empty()) view.wdl = stmt;
            } else if (!std::isdigit(static_cast<unsigned char>(stmt[0]))) {
                std::size_t sp = 0;
                while (sp < stmt.size() && !std::isspace(static_cast<unsigned char>(stmt[sp]))) ++sp;
                const std::string_view op = stmt.substr(0, sp);
                std::string_view operand = trim_sv(stmt.substr(sp));
                if (operand.size() >= 2 && operand.front() == '"' && operand.back() == '"') {
                    operand = operand.substr(1, operand.size() - 2);
                }
                if (op == "c9") {
                    view.wdl = operand;
                    view.had_c9 = true;
                } else if (op == "ce") {
                    view.ce = parse_int_sv(operand);
                }
            } else {
                // could be "0 1 c9 \"1-0\"" with counters before opcodes
                std::size_t p = 0;
                while (p < stmt.size() && (std::isdigit(static_cast<unsigned char>(stmt[p])) ||
                                           std::isspace(static_cast<unsigned char>(stmt[p])))) {
                    ++p;
                }
                std::string_view after_nums = trim_sv(stmt.substr(p));
                if (!after_nums.empty()) {
                    if (is_valid_wdl(after_nums)) {
                        if (view.wdl.empty()) view.wdl = after_nums;
                    } else if (after_nums.starts_with("c9 ")) {
                        std::string_view operand = trim_sv(after_nums.substr(3));
                        if (operand.size() >= 2 && operand.front() == '"' && operand.back() == '"') {
                            operand = operand.substr(1, operand.size() - 2);
                        }
                        view.wdl = operand;
                        view.had_c9 = true;
                    }
                }
            }
        }

        if (semi == std::string_view::npos) break;
        rest = trim_sv(rest.substr(semi + 1));
    }

    return view;
}

Result<EpdView> EpdParser::parse_book_line_view(std::string_view line,
                                                std::string_view file_path,
                                                std::uint64_t line_num) {
    line = trim_sv(line);
    if (line.empty()) {
        return make_error(ErrorCode::EPD_INVALID_SYNTAX, "Empty EPD line.", {}, {}, std::string(file_path), line_num);
    }

    std::size_t idx = 0, fen4_end = 0;
    int field_count = 0;
    while (idx < line.size() && field_count < 4) {
        while (idx < line.size() && line[idx] == ' ') ++idx;
        if (idx >= line.size()) break;
        while (idx < line.size() && line[idx] != ' ') ++idx;
        ++field_count;
        fen4_end = idx;
    }
    if (field_count < 4 || fen4_end >= line.size()) {
        return make_error(ErrorCode::EPD_INVALID_C9_WDL, "Missing c9 WDL opcode in book EPD line.",
                          std::string(line), {}, std::string(file_path), line_num);
    }

    const std::string_view tail = trim_sv(line.substr(fen4_end));
    if (tail.size() < 7 || !tail.starts_with("c9 \"") || !tail.ends_with("\";")) {
        return make_error(ErrorCode::EPD_INVALID_C9_WDL, "Book EPD line must end with 'c9 \"<WDL>\";'.",
                          std::string(line), {}, std::string(file_path), line_num);
    }

    const std::string_view wdl = tail.substr(4, tail.size() - 6);
    if (!is_valid_wdl(wdl)) {
        return make_error(ErrorCode::EPD_INVALID_C9_WDL,
                          "Invalid WDL value '" + std::string(wdl) + "' in c9 opcode.",
                          std::string(line), {}, std::string(file_path), line_num);
    }

    EpdView view;
    view.fen4 = line.substr(0, fen4_end);
    view.wdl = wdl;
    view.line_number = line_num;
    view.had_c9 = true;
    return view;
}

Result<bool> EpdParser::next_view(EpdView& out_view) {
    while (reader_.next_line(line_buf_)) {
        const std::uint64_t lnum = reader_.line_number() > 1 ? reader_.line_number() - 1 : 1;
        const std::string_view sv = trim_sv(line_buf_);
        if (sv.empty() || sv[0] == '#') continue;
        auto res = parse_line_view(sv, reader_.file_path(), lnum);
        if (!res) return res.error();
        out_view = res.value();
        return true;
    }
    return false;
}

Result<bool> EpdParser::next_book_view(EpdView& out_view) {
    while (reader_.next_line(line_buf_)) {
        const std::uint64_t lnum = reader_.line_number() > 1 ? reader_.line_number() - 1 : 1;
        const std::string_view sv = trim_sv(line_buf_);
        if (sv.empty()) continue;
        auto res = parse_book_line_view(sv, reader_.file_path(), lnum);
        if (!res) return res.error();
        out_view = res.value();
        return true;
    }
    return false;
}

Result<EpdRecord> EpdParser::parse_line(std::string_view line,
                                        std::string_view file_path,
                                        std::uint64_t line_num) {
    auto v = parse_line_view(line, file_path, line_num);
    if (!v) return v.error();
    EpdRecord rec;
    rec.fen4 = std::string(v.value().fen4);
    rec.wdl = std::string(v.value().wdl);
    rec.line_number = line_num;
    if (!rec.wdl.empty()) rec.ops["c9"] = rec.wdl;
    if (v.value().ce.has_value()) rec.ops["ce"] = std::to_string(*v.value().ce);
    return rec;
}

Result<EpdRecord> EpdParser::parse_book_line(std::string_view line,
                                             std::string_view file_path,
                                             std::uint64_t line_num) {
    auto v = parse_book_line_view(line, file_path, line_num);
    if (!v) return v.error();
    EpdRecord rec;
    rec.fen4 = std::string(v.value().fen4);
    rec.wdl = std::string(v.value().wdl);
    rec.ops["c9"] = rec.wdl;
    rec.line_number = line_num;
    return rec;
}

Result<bool> EpdParser::next_record(EpdRecord& out_record) {
    EpdView view;
    auto r = next_view(view);
    if (!r) return r.error();
    if (!r.value()) return false;
    out_record.fen4 = std::string(view.fen4);
    out_record.wdl = std::string(view.wdl);
    out_record.ops.clear();
    if (!out_record.wdl.empty()) out_record.ops["c9"] = out_record.wdl;
    if (view.ce.has_value()) out_record.ops["ce"] = std::to_string(*view.ce);
    out_record.line_number = view.line_number;
    return true;
}

Result<bool> EpdParser::next_book_record(EpdRecord& out_record) {
    EpdView view;
    auto r = next_book_view(view);
    if (!r) return r.error();
    if (!r.value()) return false;
    out_record.fen4 = std::string(view.fen4);
    out_record.wdl = std::string(view.wdl);
    out_record.ops.clear();
    out_record.ops["c9"] = out_record.wdl;
    out_record.line_number = view.line_number;
    return true;
}

Result<bool> SanParser::next_line_moves(SanLineRecord& out_record) {
    while (reader_.next_line(line_buf_)) {
        const std::uint64_t lnum = reader_.line_number() > 1 ? reader_.line_number() - 1 : 1;
        const std::string_view sv = trim_sv(line_buf_);
        if (sv.empty() || sv[0] == '#') continue;

        out_record.san_moves.clear();
        out_record.result.clear();
        out_record.line_number = lnum;

        std::size_t i = 0;
        while (i < sv.size()) {
            while (i < sv.size() && std::isspace(static_cast<unsigned char>(sv[i]))) ++i;
            if (i >= sv.size()) break;
            const std::size_t start = i;
            while (i < sv.size() && !std::isspace(static_cast<unsigned char>(sv[i]))) ++i;
            std::string_view tok = sv.substr(start, i - start);

            if (is_result_token(tok)) { out_record.result = std::string(tok); break; }
            const std::size_t dot = tok.find_last_of('.');
            if (dot != std::string_view::npos) {
                tok = tok.substr(dot + 1);
                if (tok.empty()) continue;
            }
            out_record.san_moves.emplace_back(tok);
        }

        if (!out_record.san_moves.empty()) return true;
    }
    return false;
}

}  // namespace chess_books