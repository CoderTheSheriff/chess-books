#include "bitboard.h"

#include <cctype>
#include <charconv>
#include <cstring>

namespace chess_books {

Bitboard g_knight_attacks[64]{};
Bitboard g_king_attacks[64]{};
Bitboard g_pawn_attacks[2][64]{};
Bitboard g_rays[8][64]{};
Bitboard g_between[64][64]{};
Bitboard g_line[64][64]{};

namespace {

std::uint8_t g_castling_mask[64]{};
std::uint64_t g_zobrist_piece[12][64]{};
std::uint64_t g_zobrist_side = 0;
std::uint64_t g_zobrist_castling[16]{};
std::uint64_t g_zobrist_ep[8]{};

std::uint64_t splitmix64(std::uint64_t& state) noexcept {
    std::uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

bool init_tables_once() noexcept {
    constexpr int knight_df[8] = { 1, 2, 2, 1, -1, -2, -2, -1 };
    constexpr int knight_dr[8] = { 2, 1, -1, -2, -2, -1, 1, 2 };
    constexpr int king_df[8]   = { 0, 1, 1, 1, 0, -1, -1, -1 };
    constexpr int king_dr[8]   = { 1, 1, 0, -1, -1, -1, 0, 1 };

    for (int sq = 0; sq < 64; ++sq) {
        const int f = sq & 7;
        const int r = sq >> 3;

        Bitboard kn = 0;
        for (int i = 0; i < 8; ++i) {
            const int nf = f + knight_df[i], nr = r + knight_dr[i];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) kn |= (1ULL << ((nr << 3) | nf));
        }
        g_knight_attacks[sq] = kn;

        Bitboard kg = 0;
        for (int i = 0; i < 8; ++i) {
            const int nf = f + king_df[i], nr = r + king_dr[i];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) kg |= (1ULL << ((nr << 3) | nf));
        }
        g_king_attacks[sq] = kg;

        Bitboard wp = 0;
        if (r < 7) {
            if (f > 0) wp |= (1ULL << (((r + 1) << 3) | (f - 1)));
            if (f < 7) wp |= (1ULL << (((r + 1) << 3) | (f + 1)));
        }
        g_pawn_attacks[WHITE][sq] = wp;

        Bitboard bp = 0;
        if (r > 0) {
            if (f > 0) bp |= (1ULL << (((r - 1) << 3) | (f - 1)));
            if (f < 7) bp |= (1ULL << (((r - 1) << 3) | (f + 1)));
        }
        g_pawn_attacks[BLACK][sq] = bp;

        for (int d = 0; d < 8; ++d) {
            Bitboard ray = 0;
            int nf = f + king_df[d], nr = r + king_dr[d];
            while (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
                ray |= (1ULL << ((nr << 3) | nf));
                nf += king_df[d];
                nr += king_dr[d];
            }
            g_rays[d][sq] = ray;
        }

        g_castling_mask[sq] = ALL_CASTLING;
    }

    for (int s1 = 0; s1 < 64; ++s1) {
        for (int s2 = 0; s2 < 64; ++s2) {
            if (s1 == s2) continue;
            const Bitboard b1 = 1ULL << s1;
            const Bitboard b2 = 1ULL << s2;
            if (rook_attacks(static_cast<Square>(s1), 0) & b2) {
                g_line[s1][s2] = (rook_attacks(static_cast<Square>(s1), 0) &
                                  rook_attacks(static_cast<Square>(s2), 0)) | b1 | b2;
                g_between[s1][s2] = rook_attacks(static_cast<Square>(s1), b2) &
                                    rook_attacks(static_cast<Square>(s2), b1);
            } else if (bishop_attacks(static_cast<Square>(s1), 0) & b2) {
                g_line[s1][s2] = (bishop_attacks(static_cast<Square>(s1), 0) &
                                  bishop_attacks(static_cast<Square>(s2), 0)) | b1 | b2;
                g_between[s1][s2] = bishop_attacks(static_cast<Square>(s1), b2) &
                                    bishop_attacks(static_cast<Square>(s2), b1);
            }
        }
    }

    g_castling_mask[make_square(0, 0)] &= static_cast<std::uint8_t>(~WQ_CASTLE);
    g_castling_mask[make_square(4, 0)] &= static_cast<std::uint8_t>(~(WK_CASTLE | WQ_CASTLE));
    g_castling_mask[make_square(7, 0)] &= static_cast<std::uint8_t>(~WK_CASTLE);
    g_castling_mask[make_square(0, 7)] &= static_cast<std::uint8_t>(~BQ_CASTLE);
    g_castling_mask[make_square(4, 7)] &= static_cast<std::uint8_t>(~(BK_CASTLE | BQ_CASTLE));
    g_castling_mask[make_square(7, 7)] &= static_cast<std::uint8_t>(~BK_CASTLE);

    std::uint64_t seed = 0xC0FFEE123456789BULL;
    for (int p = 0; p < 12; ++p) {
        for (int sq = 0; sq < 64; ++sq) g_zobrist_piece[p][sq] = splitmix64(seed);
    }
    g_zobrist_side = splitmix64(seed);
    for (int i = 0; i < 16; ++i) g_zobrist_castling[i] = splitmix64(seed);
    for (int i = 0; i < 8; ++i) g_zobrist_ep[i] = splitmix64(seed);

    return true;
}

char piece_to_char(Piece p) noexcept {
    static constexpr char TABLE[13] = {
        'P', 'N', 'B', 'R', 'Q', 'K',
        'p', 'n', 'b', 'r', 'q', 'k', '.'
    };
    return TABLE[p <= NO_PIECE ? p : NO_PIECE];
}

Piece char_to_piece(char c) noexcept {
    switch (c) {
        case 'P': return W_PAWN;   case 'N': return W_KNIGHT; case 'B': return W_BISHOP;
        case 'R': return W_ROOK;   case 'Q': return W_QUEEN;  case 'K': return W_KING;
        case 'p': return B_PAWN;   case 'n': return B_KNIGHT; case 'b': return B_BISHOP;
        case 'r': return B_ROOK;   case 'q': return B_QUEEN;  case 'k': return B_KING;
        default:  return NO_PIECE;
    }
}

char promo_to_uci_char(PieceType pt) noexcept {
    switch (pt) {
        case KNIGHT: return 'n'; case BISHOP: return 'b';
        case ROOK:   return 'r'; case QUEEN:  return 'q';
        default:     return '\0';
    }
}

std::string_view trim_sv(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return sv;
}

}  // namespace

void init_bitboards() noexcept {
    static const bool s_inited = init_tables_once();
    (void)s_inited;
}

bool is_valid_wdl(std::string_view wdl) noexcept {
    return wdl == "1-0" || wdl == "0-1" || wdl == "1/2-1/2" || wdl == "*";
}

Board::Board(EmptyTag) noexcept {
    init_bitboards();
    clear_board();
}

Board::Board() : Board(EmptyTag{}) {
    reset();
}

void Board::clear_board() noexcept {
    std::memset(pieces_, 0, sizeof(pieces_));
    std::memset(occ_, 0, sizeof(occ_));
    mailbox_.fill(NO_PIECE);
    side_ = WHITE;
    castling_ = NO_CASTLING;
    ep_square_ = SQ_NONE;
    halfmove_clock_ = 0;
    fullmove_number_ = 1;
    hash_ = 0;
}

void Board::put_piece(Piece p, Square sq) noexcept {
    const Bitboard bit = 1ULL << sq;
    const Color c = color_of(p);
    const PieceType pt = type_of(p);
    pieces_[c][pt] |= bit;
    occ_[c] |= bit;
    occ_[2] |= bit;
    mailbox_[sq] = p;
    hash_ ^= g_zobrist_piece[p][sq];
}

void Board::remove_piece(Square sq) noexcept {
    const Piece p = mailbox_[sq];
    if (p == NO_PIECE) return;
    const Bitboard bit = 1ULL << sq;
    const Color c = color_of(p);
    const PieceType pt = type_of(p);
    pieces_[c][pt] ^= bit;
    occ_[c] ^= bit;
    occ_[2] ^= bit;
    mailbox_[sq] = NO_PIECE;
    hash_ ^= g_zobrist_piece[p][sq];
}

void Board::move_piece(Square from, Square to) noexcept {
    const Piece p = mailbox_[from];
    const Bitboard mask = (1ULL << from) | (1ULL << to);
    const Color c = color_of(p);
    const PieceType pt = type_of(p);
    pieces_[c][pt] ^= mask;
    occ_[c] ^= mask;
    occ_[2] ^= mask;
    mailbox_[from] = NO_PIECE;
    mailbox_[to] = p;
    hash_ ^= g_zobrist_piece[p][from] ^ g_zobrist_piece[p][to];
}

void Board::recompute_hash() noexcept {
    std::uint64_t h = 0;
    for (Square sq = 0; sq < 64; ++sq) {
        if (mailbox_[sq] != NO_PIECE) h ^= g_zobrist_piece[mailbox_[sq]][sq];
    }
    if (side_ == BLACK) h ^= g_zobrist_side;
    h ^= g_zobrist_castling[castling_ & 0x0F];
    if (ep_square_ != SQ_NONE) h ^= g_zobrist_ep[file_of(ep_square_)];
    hash_ = h;
}

void Board::reset() {
    (void)set_fen(STARTPOS_FEN);
}

Result<void> Board::set_fen(std::string_view fen) {
    fen = trim_sv(fen);
    if (fen.empty()) return make_error(ErrorCode::FEN_INVALID_FORMAT, "Empty FEN string.");

    std::array<std::string_view, 6> fields{};
    std::size_t nfields = 0;
    std::size_t i = 0;
    while (i < fen.size() && nfields < 6) {
        while (i < fen.size() && std::isspace(static_cast<unsigned char>(fen[i]))) ++i;
        if (i >= fen.size()) break;
        const std::size_t start = i;
        while (i < fen.size() && !std::isspace(static_cast<unsigned char>(fen[i]))) ++i;
        fields[nfields++] = fen.substr(start, i - start);
    }

    if (nfields < 4) {
        return make_error(ErrorCode::FEN_INVALID_FORMAT, "FEN/EPD has fewer than 4 fields.", std::string(fen));
    }

    Board tmp(EmptyTag{});

    const std::string_view placement = fields[0];
    int rank = 7, file = 0;
    for (char c : placement) {
        if (c == '/') {
            if (file != 8) return make_error(ErrorCode::FEN_INVALID_BOARD, "FEN rank does not have 8 squares.", std::string(placement));
            --rank;
            file = 0;
            if (rank < 0) return make_error(ErrorCode::FEN_INVALID_BOARD, "FEN board has more than 8 ranks.", std::string(placement));
        } else if (c >= '1' && c <= '8') {
            file += (c - '0');
            if (file > 8) return make_error(ErrorCode::FEN_INVALID_BOARD, "FEN rank exceeds 8 files.", std::string(placement));
        } else {
            const Piece p = char_to_piece(c);
            if (p == NO_PIECE || file >= 8) {
                std::string m = "Invalid piece '";
                m.push_back(c);
                m += "' in FEN.";
                return make_error(ErrorCode::FEN_INVALID_BOARD, std::move(m), std::string(placement));
            }
            tmp.put_piece(p, make_square(file, rank));
            ++file;
        }
    }
    if (rank != 0 || file != 8) {
        return make_error(ErrorCode::FEN_INVALID_BOARD, "FEN board must have 8 ranks of 8 squares.", std::string(placement));
    }

    if (fields[1] == "w") tmp.side_ = WHITE;
    else if (fields[1] == "b") tmp.side_ = BLACK;
    else return make_error(ErrorCode::FEN_INVALID_SIDE, "Invalid side to move '" + std::string(fields[1]) + "'.", std::string(fen));

    if (fields[2] != "-") {
        std::uint8_t seen = 0;
        for (char c : fields[2]) {
            std::uint8_t bit = 0;
            if (c == 'K') bit = WK_CASTLE;
            else if (c == 'Q') bit = WQ_CASTLE;
            else if (c == 'k') bit = BK_CASTLE;
            else if (c == 'q') bit = BQ_CASTLE;
            else {
                std::string m = "Invalid castling char '";
                m.push_back(c);
                m += "'.";
                return make_error(ErrorCode::FEN_INVALID_CASTLING, std::move(m), std::string(fen));
            }
            if (seen & bit) return make_error(ErrorCode::FEN_INVALID_CASTLING, "Duplicate castling right in FEN.", std::string(fen));
            seen |= bit;
        }
        tmp.castling_ = seen;
    }

    if (fields[3] != "-") {
        if (fields[3].size() != 2 || fields[3][0] < 'a' || fields[3][0] > 'h' ||
            fields[3][1] < '1' || fields[3][1] > '8') {
            return make_error(ErrorCode::FEN_INVALID_EP, "Invalid en passant square '" + std::string(fields[3]) + "'.", std::string(fen));
        }
        const int ef = fields[3][0] - 'a';
        const int er = fields[3][1] - '1';
        if (er != ((tmp.side_ == WHITE) ? 5 : 2)) {
            return make_error(ErrorCode::FEN_INVALID_EP, "En passant square doesn't match side to move.", std::string(fen));
        }
        tmp.ep_square_ = make_square(ef, er);
    }

    if (nfields >= 5 && std::isdigit(static_cast<unsigned char>(fields[4][0]))) {
        std::uint16_t hm = 0;
        auto [p1, ec1] = std::from_chars(fields[4].data(), fields[4].data() + fields[4].size(), hm);
        if (ec1 != std::errc() || p1 != fields[4].data() + fields[4].size()) {
            return make_error(ErrorCode::FEN_INVALID_COUNTERS, "Invalid halfmove clock.", std::string(fen));
        }
        tmp.halfmove_clock_ = hm;
    }
    if (nfields >= 6 && std::isdigit(static_cast<unsigned char>(fields[5][0]))) {
        std::uint16_t fm = 1;
        auto [p2, ec2] = std::from_chars(fields[5].data(), fields[5].data() + fields[5].size(), fm);
        if (ec2 != std::errc() || p2 != fields[5].data() + fields[5].size() || fm == 0) {
            return make_error(ErrorCode::FEN_INVALID_COUNTERS, "Invalid fullmove number.", std::string(fen));
        }
        tmp.fullmove_number_ = fm;
    }

    // basic legality checks
    if (popcount64(tmp.pieces_[WHITE][KING]) != 1 || popcount64(tmp.pieces_[BLACK][KING]) != 1) {
        return make_error(ErrorCode::FEN_ILLEGAL_POSITION, "Both sides must have exactly one king.", std::string(fen));
    }
    if (popcount64(tmp.pieces_[WHITE][PAWN]) > 8 || popcount64(tmp.pieces_[BLACK][PAWN]) > 8) {
        return make_error(ErrorCode::FEN_ILLEGAL_POSITION, "Too many pawns for one side (>8).", std::string(fen));
    }
    if (popcount64(tmp.occ_[WHITE]) > 16 || popcount64(tmp.occ_[BLACK]) > 16) {
        return make_error(ErrorCode::FEN_ILLEGAL_POSITION, "Too many pieces for one side (>16).", std::string(fen));
    }
    if ((tmp.pieces_[WHITE][PAWN] | tmp.pieces_[BLACK][PAWN]) & 0xFF000000000000FFULL) {
        return make_error(ErrorCode::FEN_ILLEGAL_POSITION, "Pawns cannot sit on rank 1 or 8.", std::string(fen));
    }
    if (tmp.in_check(~tmp.side_)) {
        return make_error(ErrorCode::FEN_ILLEGAL_POSITION, "Opponent king is already in check.", std::string(fen));
    }

    tmp.recompute_hash();
    *this = tmp;
    return Result<void>::success();
}

void Board::sanitize_state() noexcept {
    bool changed = false;

    // drop castling rights if king/rook not on starting squares
    std::uint8_t c = castling_;
    if (mailbox_[4] != W_KING) c &= static_cast<std::uint8_t>(~(WK_CASTLE | WQ_CASTLE));
    if (mailbox_[7] != W_ROOK) c &= static_cast<std::uint8_t>(~WK_CASTLE);
    if (mailbox_[0] != W_ROOK) c &= static_cast<std::uint8_t>(~WQ_CASTLE);
    if (mailbox_[60] != B_KING) c &= static_cast<std::uint8_t>(~(BK_CASTLE | BQ_CASTLE));
    if (mailbox_[63] != B_ROOK) c &= static_cast<std::uint8_t>(~BK_CASTLE);
    if (mailbox_[56] != B_ROOK) c &= static_cast<std::uint8_t>(~BQ_CASTLE);
    if (c != castling_) {
        castling_ = c;
        changed = true;
    }

    // drop bogus ep square if target occupied or double-pushed pawn missing
    if (ep_square_ != SQ_NONE) {
        const Square pawn_sq = static_cast<Square>(side_ == WHITE ? ep_square_ - 8 : ep_square_ + 8);
        const Piece expected_pawn = (side_ == WHITE) ? B_PAWN : W_PAWN;
        if (mailbox_[ep_square_] != NO_PIECE || mailbox_[pawn_sq] != expected_pawn) {
            ep_square_ = SQ_NONE;
            changed = true;
        }
    }

    if (changed) recompute_hash();
}

void Board::append_epd(Writer& out) const {
    char tmp[96];
    char* p = tmp;

    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        const int base = r << 3;
        for (int f = 0; f < 8; ++f) {
            const Piece pc = mailbox_[base | f];
            if (pc == NO_PIECE) {
                ++empty;
            } else {
                if (empty > 0) { *p++ = static_cast<char>('0' + empty); empty = 0; }
                *p++ = piece_to_char(pc);
            }
        }
        if (empty > 0) *p++ = static_cast<char>('0' + empty);
        if (r > 0) *p++ = '/';
    }

    *p++ = ' ';
    *p++ = (side_ == WHITE ? 'w' : 'b');
    *p++ = ' ';

    if (castling_ == NO_CASTLING) {
        *p++ = '-';
    } else {
        if (castling_ & WK_CASTLE) *p++ = 'K';
        if (castling_ & WQ_CASTLE) *p++ = 'Q';
        if (castling_ & BK_CASTLE) *p++ = 'k';
        if (castling_ & BQ_CASTLE) *p++ = 'q';
    }

    *p++ = ' ';
    if (ep_square_ == SQ_NONE) {
        *p++ = '-';
    } else {
        *p++ = static_cast<char>('a' + file_of(ep_square_));
        *p++ = static_cast<char>('1' + rank_of(ep_square_));
    }

    out.append(std::string_view(tmp, static_cast<std::size_t>(p - tmp)));
}

void Board::append_book_epd(Writer& out, std::string_view wdl) const {
    append_epd(out);
    out.append(" c9 \"");
    out.append(wdl);
    out.append("\";");
}

void Board::append_fen(Writer& out) const {
    append_epd(out);
    out.append_char(' ');
    out.append_uint(halfmove_clock_);
    out.append_char(' ');
    out.append_uint(fullmove_number_);
}

std::string Board::to_epd() const {
    std::string s;
    s.reserve(72);
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            const Piece p = mailbox_[make_square(f, r)];
            if (p == NO_PIECE) {
                ++empty;
            } else {
                if (empty > 0) { s.push_back(static_cast<char>('0' + empty)); empty = 0; }
                s.push_back(piece_to_char(p));
            }
        }
        if (empty > 0) s.push_back(static_cast<char>('0' + empty));
        if (r > 0) s.push_back('/');
    }
    s.push_back(' ');
    s.push_back(side_ == WHITE ? 'w' : 'b');
    s.push_back(' ');
    if (castling_ == NO_CASTLING) {
        s.push_back('-');
    } else {
        if (castling_ & WK_CASTLE) s.push_back('K');
        if (castling_ & WQ_CASTLE) s.push_back('Q');
        if (castling_ & BK_CASTLE) s.push_back('k');
        if (castling_ & BQ_CASTLE) s.push_back('q');
    }
    s.push_back(' ');
    if (ep_square_ == SQ_NONE) {
        s.push_back('-');
    } else {
        s.push_back(static_cast<char>('a' + file_of(ep_square_)));
        s.push_back(static_cast<char>('1' + rank_of(ep_square_)));
    }
    return s;
}

std::string Board::to_book_epd(std::string_view wdl) const {
    std::string s = to_epd();
    s += " c9 \"";
    s += wdl;
    s += "\";";
    return s;
}

std::string Board::to_fen() const {
    std::string s = to_epd();
    s.push_back(' ');
    s += std::to_string(halfmove_clock_);
    s.push_back(' ');
    s += std::to_string(fullmove_number_);
    return s;
}

void Board::print_ascii(Writer& out) const {
    out.append_colored(ANSI::DIM, "  +---+---+---+---+---+---+---+---+\n");
    for (int r = 7; r >= 0; --r) {
        out.append_colored(ANSI::BOLD_CYAN, std::string_view("12345678" + r, 1));
        out.append_colored(ANSI::DIM, " |");
        for (int f = 0; f < 8; ++f) {
            const Piece p = mailbox_[make_square(f, r)];
            out.append_char(' ');
            if (p == NO_PIECE) {
                out.append_colored(ANSI::DIM, ".");
            } else {
                const char ch = piece_to_char(p);
                out.append_colored(color_of(p) == WHITE ? ANSI::BOLD_WHITE : ANSI::BOLD_YELLOW,
                                   std::string_view(&ch, 1));
            }
            out.append_colored(ANSI::DIM, " |");
        }
        out.newline();
        out.append_colored(ANSI::DIM, "  +---+---+---+---+---+---+---+---+\n");
    }
    out.append_colored(ANSI::BOLD_CYAN, "    a   b   c   d   e   f   g   h\n");
    out.append("FEN: ");
    append_fen(out);
    out.newline();
    out.flush();
}

void Board::make_move(Move m, StateUndo& undo) noexcept {
    undo.hash = hash_;
    undo.castling_rights = castling_;
    undo.ep_square = ep_square_;
    undo.halfmove_clock = halfmove_clock_;

    const Color us = side_;
    const Square from = m.from();
    const Square to = m.to();
    const MoveFlag flag = m.flag();

    if (ep_square_ != SQ_NONE) {
        hash_ ^= g_zobrist_ep[file_of(ep_square_)];
        ep_square_ = SQ_NONE;
    }
    hash_ ^= g_zobrist_castling[castling_ & 0x0F];

    halfmove_clock_ = (m.moved() == PAWN || m.is_capture()) ? 0 : static_cast<std::uint16_t>(halfmove_clock_ + 1);

    if (flag == MOVE_EN_PASSANT) {
        remove_piece(static_cast<Square>(us == WHITE ? to - 8 : to + 8));
        move_piece(from, to);
    } else if (flag == MOVE_CASTLE_KS) {
        move_piece(from, to);
        move_piece(us == WHITE ? 7 : 63, us == WHITE ? 5 : 61);
    } else if (flag == MOVE_CASTLE_QS) {
        move_piece(from, to);
        move_piece(us == WHITE ? 0 : 56, us == WHITE ? 3 : 59);
    } else {
        if (m.captured() != PIECE_TYPE_NONE) remove_piece(to);
        if (m.is_promotion()) {
            remove_piece(from);
            put_piece(make_piece(us, m.promotion()), to);
        } else {
            move_piece(from, to);
        }
        if (flag == MOVE_DOUBLE_PUSH) {
            ep_square_ = static_cast<Square>(us == WHITE ? from + 8 : from - 8);
            hash_ ^= g_zobrist_ep[file_of(ep_square_)];
        }
    }

    castling_ &= static_cast<std::uint8_t>(g_castling_mask[from] & g_castling_mask[to]);
    hash_ ^= g_zobrist_castling[castling_ & 0x0F];

    if (us == BLACK) ++fullmove_number_;
    side_ = ~us;
    hash_ ^= g_zobrist_side;
}

void Board::unmake_move(Move m, const StateUndo& undo) noexcept {
    side_ = ~side_;
    const Color us = side_;
    const Color them = ~us;
    if (us == BLACK) --fullmove_number_;

    const Square from = m.from();
    const Square to = m.to();
    const MoveFlag flag = m.flag();

    if (flag == MOVE_EN_PASSANT) {
        move_piece(to, from);
        put_piece(make_piece(them, PAWN), static_cast<Square>(us == WHITE ? to - 8 : to + 8));
    } else if (flag == MOVE_CASTLE_KS) {
        move_piece(to, from);
        move_piece(us == WHITE ? 5 : 61, us == WHITE ? 7 : 63);
    } else if (flag == MOVE_CASTLE_QS) {
        move_piece(to, from);
        move_piece(us == WHITE ? 3 : 59, us == WHITE ? 0 : 56);
    } else {
        if (m.is_promotion()) {
            remove_piece(to);
            put_piece(make_piece(us, PAWN), from);
        } else {
            move_piece(to, from);
        }
        if (m.captured() != PIECE_TYPE_NONE) put_piece(make_piece(them, m.captured()), to);
    }

    castling_ = undo.castling_rights;
    ep_square_ = undo.ep_square;
    halfmove_clock_ = undo.halfmove_clock;
    hash_ = undo.hash;
}

Square Board::king_square(Color c) const noexcept {
    const Bitboard kb = pieces_[c][KING];
    return kb ? lsb(kb) : SQ_NONE;
}

Bitboard Board::attackers_to(Square sq, Color by, Bitboard occ) const noexcept {
    return (g_pawn_attacks[~by][sq] & pieces_[by][PAWN]) |
           (g_knight_attacks[sq] & pieces_[by][KNIGHT]) |
           (g_king_attacks[sq] & pieces_[by][KING]) |
           (bishop_attacks(sq, occ) & (pieces_[by][BISHOP] | pieces_[by][QUEEN])) |
           (rook_attacks(sq, occ) & (pieces_[by][ROOK] | pieces_[by][QUEEN]));
}

bool Board::is_square_attacked_occ(Square sq, Color by, Bitboard occ) const noexcept {
    if (g_pawn_attacks[~by][sq] & pieces_[by][PAWN]) return true;
    if (g_knight_attacks[sq] & pieces_[by][KNIGHT]) return true;
    if (g_king_attacks[sq] & pieces_[by][KING]) return true;
    const Bitboard diag = pieces_[by][BISHOP] | pieces_[by][QUEEN];
    if (diag && (bishop_attacks(sq, occ) & diag)) return true;
    const Bitboard orth = pieces_[by][ROOK] | pieces_[by][QUEEN];
    if (orth && (rook_attacks(sq, occ) & orth)) return true;
    return false;
}

bool Board::is_square_attacked(Square sq, Color by) const noexcept {
    return is_square_attacked_occ(sq, by, occ_[2]);
}

bool Board::in_check(Color c) const noexcept {
    const Square ksq = king_square(c);
    return ksq != SQ_NONE && is_square_attacked_occ(ksq, ~c, occ_[2]);
}

bool Board::in_check() const noexcept {
    return in_check(side_);
}

int Board::total_piece_count() const noexcept {
    return popcount64(occ_[2]);
}

int Board::piece_count(Color c, PieceType pt) const noexcept {
    return popcount64(pieces_[c][pt]);
}

int Board::material_balance() const noexcept {
    static constexpr int VALUES[6] = {1, 3, 3, 5, 9, 0};
    int score = 0;
    for (int pt = PAWN; pt <= QUEEN; ++pt) {
        score += VALUES[pt] * (popcount64(pieces_[WHITE][pt]) - popcount64(pieces_[BLACK][pt]));
    }
    return score;
}

bool Board::is_insufficient_material() const noexcept {
    if (pieces_[WHITE][PAWN] | pieces_[BLACK][PAWN] |
        pieces_[WHITE][ROOK] | pieces_[BLACK][ROOK] |
        pieces_[WHITE][QUEEN] | pieces_[BLACK][QUEEN]) {
        return false;
    }
    const int wn = popcount64(pieces_[WHITE][KNIGHT]);
    const int wb = popcount64(pieces_[WHITE][BISHOP]);
    const int bn = popcount64(pieces_[BLACK][KNIGHT]);
    const int bb = popcount64(pieces_[BLACK][BISHOP]);
    const int total_minor = wn + wb + bn + bb;

    if (total_minor <= 1) return true;
    if (total_minor == 2 && wb == 1 && bb == 1) {
        constexpr Bitboard LIGHT_SQ = 0x55AA55AA55AA55AAULL;
        return ((pieces_[WHITE][BISHOP] & LIGHT_SQ) != 0) == ((pieces_[BLACK][BISHOP] & LIGHT_SQ) != 0);
    }
    return false;
}

std::string Board::move_to_uci(Move m) {
    if (m.is_null()) return "0000";
    std::string s;
    s.reserve(5);
    s.push_back(static_cast<char>('a' + file_of(m.from())));
    s.push_back(static_cast<char>('1' + rank_of(m.from())));
    s.push_back(static_cast<char>('a' + file_of(m.to())));
    s.push_back(static_cast<char>('1' + rank_of(m.to())));
    if (m.is_promotion()) s.push_back(promo_to_uci_char(m.promotion()));
    return s;
}

}  // namespace chess_books