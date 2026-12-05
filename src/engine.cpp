#include "engine.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstring>

namespace chess_books {

namespace {

enum RayDir : int {
    DIR_N  = 0,
    DIR_NE = 1,
    DIR_E  = 2,
    DIR_SE = 3,
    DIR_S  = 4,
    DIR_SW = 5,
    DIR_W  = 6,
    DIR_NW = 7
};

Bitboard g_knight_attacks[64]{};
Bitboard g_king_attacks[64]{};
Bitboard g_pawn_attacks[2][64]{};
Bitboard g_rays[8][64]{};
Bitboard g_between[64][64]{};
Bitboard g_line[64][64]{};
std::uint8_t g_castling_mask[64]{};

std::uint64_t g_zobrist_piece[12][64]{};
std::uint64_t g_zobrist_side = 0;
std::uint64_t g_zobrist_castling[16]{};
std::uint64_t g_zobrist_ep[8]{};

constexpr int popcount64(Bitboard bb) noexcept { return std::popcount(bb); }
constexpr Square lsb(Bitboard bb) noexcept { return static_cast<Square>(std::countr_zero(bb)); }
constexpr Square msb(Bitboard bb) noexcept { return static_cast<Square>(63 - std::countl_zero(bb)); }

constexpr Square pop_lsb(Bitboard& bb) noexcept {
    const Square sq = lsb(bb);
    bb &= bb - 1;
    return sq;
}

std::uint64_t splitmix64(std::uint64_t& state) noexcept {
    std::uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

inline Bitboard ray_pos_attacks(Square sq, RayDir dir, Bitboard occ) noexcept {
    Bitboard attacks = g_rays[dir][sq];
    Bitboard blockers = attacks & occ;
    if (blockers) attacks ^= g_rays[dir][lsb(blockers)];
    return attacks;
}

inline Bitboard ray_neg_attacks(Square sq, RayDir dir, Bitboard occ) noexcept {
    Bitboard attacks = g_rays[dir][sq];
    Bitboard blockers = attacks & occ;
    if (blockers) attacks ^= g_rays[dir][msb(blockers)];
    return attacks;
}

inline Bitboard bishop_attacks(Square sq, Bitboard occ) noexcept {
    return ray_pos_attacks(sq, DIR_NE, occ) | ray_pos_attacks(sq, DIR_NW, occ) |
           ray_neg_attacks(sq, DIR_SE, occ) | ray_neg_attacks(sq, DIR_SW, occ);
}

inline Bitboard rook_attacks(Square sq, Bitboard occ) noexcept {
    return ray_pos_attacks(sq, DIR_N, occ) | ray_pos_attacks(sq, DIR_E, occ) |
           ray_neg_attacks(sq, DIR_S, occ) | ray_neg_attacks(sq, DIR_W, occ);
}

inline Bitboard queen_attacks(Square sq, Bitboard occ) noexcept {
    return bishop_attacks(sq, occ) | rook_attacks(sq, occ);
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

    // Precompute line and between bitboards for pin/checkmask legal movegen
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

std::string_view trim_sv(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return sv;
}

}  // namespace

bool is_valid_wdl(std::string_view wdl) noexcept {
    return wdl == "1-0" || wdl == "0-1" || wdl == "1/2-1/2";
}

Board::Board(EmptyTag) noexcept {
    static const bool s_inited = init_tables_once();
    (void)s_inited;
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
                return make_error(ErrorCode::FEN_INVALID_BOARD, std::string("Invalid piece '") + c + "' in FEN.", std::string(placement));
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
            else return make_error(ErrorCode::FEN_INVALID_CASTLING, std::string("Invalid castling char '") + c + "'.", std::string(fen));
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

    if (popcount64(tmp.pieces_[WHITE][KING]) != 1 || popcount64(tmp.pieces_[BLACK][KING]) != 1) {
        return make_error(ErrorCode::FEN_ILLEGAL_POSITION, "Both sides must have exactly one king.", std::string(fen));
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

void Board::append_epd(FastPrinter& out) const {
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            const Piece p = mailbox_[make_square(f, r)];
            if (p == NO_PIECE) {
                ++empty;
            } else {
                if (empty > 0) { out.append_char(static_cast<char>('0' + empty)); empty = 0; }
                out.append_char(piece_to_char(p));
            }
        }
        if (empty > 0) out.append_char(static_cast<char>('0' + empty));
        if (r > 0) out.append_char('/');
    }

    out.append_char(' ');
    out.append_char(side_ == WHITE ? 'w' : 'b');
    out.append_char(' ');

    if (castling_ == NO_CASTLING) {
        out.append_char('-');
    } else {
        if (castling_ & WK_CASTLE) out.append_char('K');
        if (castling_ & WQ_CASTLE) out.append_char('Q');
        if (castling_ & BK_CASTLE) out.append_char('k');
        if (castling_ & BQ_CASTLE) out.append_char('q');
    }

    out.append_char(' ');
    if (ep_square_ == SQ_NONE) {
        out.append_char('-');
    } else {
        out.append_char(static_cast<char>('a' + file_of(ep_square_)));
        out.append_char(static_cast<char>('1' + rank_of(ep_square_)));
    }
}

void Board::append_book_epd(FastPrinter& out, std::string_view wdl) const {
    append_epd(out);
    out.append(" c9 \"");
    out.append(wdl);
    out.append("\";");
}

void Board::append_fen(FastPrinter& out) const {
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

void Board::print_ascii(FastPrinter& out) const {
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

// Direct legal move generator using checkmask + pin rays (no make/unmake probes)
void Board::generate_legal_moves(MoveList& out) const noexcept {
    out.clear();
    const Color us = side_;
    const Color them = ~us;
    const Square ksq = king_square(us);
    if (ksq == SQ_NONE) return;

    const Bitboard us_occ = occ_[us];
    const Bitboard them_occ = occ_[them];
    const Bitboard all_occ = occ_[2];
    const Bitboard empty = ~all_occ;
    const Bitboard occ_no_king = all_occ ^ (1ULL << ksq);

    // King moves first (always valid in single, double, or zero check)
    Bitboard king_att = g_king_attacks[ksq] & ~us_occ;
    while (king_att) {
        const Square to = pop_lsb(king_att);
        if (!is_square_attacked_occ(to, them, occ_no_king)) {
            out.push(Move(ksq, to, KING, type_of(mailbox_[to])));
        }
    }

    const Bitboard checkers = attackers_to(ksq, them, all_occ);
    const int num_checkers = popcount64(checkers);
    if (num_checkers >= 2) return;  // double check: only king can move

    const Bitboard check_mask = (num_checkers == 1)
        ? (g_between[ksq][lsb(checkers)] | checkers)
        : ~0ULL;

    // Find all friendly pieces pinned to our king
    Bitboard pinned = 0;
    Bitboard pinners =
        (rook_attacks(ksq, them_occ) & (pieces_[them][ROOK] | pieces_[them][QUEEN])) |
        (bishop_attacks(ksq, them_occ) & (pieces_[them][BISHOP] | pieces_[them][QUEEN]));
    while (pinners) {
        const Square psq = pop_lsb(pinners);
        const Bitboard b = g_between[ksq][psq] & us_occ;
        if (popcount64(b) == 1) pinned |= b;
    }

    // Castling (only when not in check)
    if (num_checkers == 0) {
        if (us == WHITE && ksq == 4) {
            if ((castling_ & WK_CASTLE) && !(all_occ & ((1ULL << 5) | (1ULL << 6))) &&
                mailbox_[7] == W_ROOK &&
                !is_square_attacked_occ(5, BLACK, all_occ) &&
                !is_square_attacked_occ(6, BLACK, all_occ)) {
                out.push(Move(4, 6, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_KS));
            }
            if ((castling_ & WQ_CASTLE) && !(all_occ & ((1ULL << 1) | (1ULL << 2) | (1ULL << 3))) &&
                mailbox_[0] == W_ROOK &&
                !is_square_attacked_occ(3, BLACK, all_occ) &&
                !is_square_attacked_occ(2, BLACK, all_occ)) {
                out.push(Move(4, 2, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_QS));
            }
        } else if (us == BLACK && ksq == 60) {
            if ((castling_ & BK_CASTLE) && !(all_occ & ((1ULL << 61) | (1ULL << 62))) &&
                mailbox_[63] == B_ROOK &&
                !is_square_attacked_occ(61, WHITE, all_occ) &&
                !is_square_attacked_occ(62, WHITE, all_occ)) {
                out.push(Move(60, 62, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_KS));
            }
            if ((castling_ & BQ_CASTLE) && !(all_occ & ((1ULL << 57) | (1ULL << 58) | (1ULL << 59))) &&
                mailbox_[56] == B_ROOK &&
                !is_square_attacked_occ(59, WHITE, all_occ) &&
                !is_square_attacked_occ(58, WHITE, all_occ)) {
                out.push(Move(60, 58, KING, PIECE_TYPE_NONE, PIECE_TYPE_NONE, MOVE_CASTLE_QS));
            }
        }
    }

    // Pawns
    Bitboard pawns = pieces_[us][PAWN];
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
            const PieceType cap_pt = type_of(mailbox_[to]);
            if (rank_of(to) == promo_rank) {
                out.push(Move(from, to, PAWN, cap_pt, QUEEN));
                out.push(Move(from, to, PAWN, cap_pt, ROOK));
                out.push(Move(from, to, PAWN, cap_pt, BISHOP));
                out.push(Move(from, to, PAWN, cap_pt, KNIGHT));
            } else {
                out.push(Move(from, to, PAWN, cap_pt));
            }
        }

        // En passant needs explicit post-capture occupancy check for horizontal rank pins
        if (ep_square_ != SQ_NONE && (g_pawn_attacks[us][from] & (1ULL << ep_square_))) {
            const Square cap_sq = static_cast<Square>(us == WHITE ? ep_square_ - 8 : ep_square_ + 8);
            const Bitboard occ_ep = (all_occ ^ from_bb ^ (1ULL << cap_sq)) | (1ULL << ep_square_);
            const Bitboard them_orth = pieces_[them][ROOK] | pieces_[them][QUEEN];
            const Bitboard them_diag = pieces_[them][BISHOP] | pieces_[them][QUEEN];
            const Bitboard them_pawns_after = pieces_[them][PAWN] ^ (1ULL << cap_sq);
            const bool ep_in_check =
                (g_pawn_attacks[us][ksq] & them_pawns_after) ||
                (g_knight_attacks[ksq] & pieces_[them][KNIGHT]) ||
                (rook_attacks(ksq, occ_ep) & them_orth) ||
                (bishop_attacks(ksq, occ_ep) & them_diag);
            if (!ep_in_check) {
                out.push(Move(from, ep_square_, PAWN, PAWN, PIECE_TYPE_NONE, MOVE_EN_PASSANT));
            }
        }
    }

    // Knights (a pinned knight can never move)
    Bitboard knights = pieces_[us][KNIGHT] & ~pinned;
    while (knights) {
        const Square from = pop_lsb(knights);
        Bitboard att = g_knight_attacks[from] & ~us_occ & check_mask;
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, KNIGHT, type_of(mailbox_[to])));
        }
    }

    // Bishops
    Bitboard bishops = pieces_[us][BISHOP];
    while (bishops) {
        const Square from = pop_lsb(bishops);
        Bitboard att = bishop_attacks(from, all_occ) & ~us_occ & check_mask;
        if (pinned & (1ULL << from)) att &= g_line[ksq][from];
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, BISHOP, type_of(mailbox_[to])));
        }
    }

    // Rooks
    Bitboard rooks = pieces_[us][ROOK];
    while (rooks) {
        const Square from = pop_lsb(rooks);
        Bitboard att = rook_attacks(from, all_occ) & ~us_occ & check_mask;
        if (pinned & (1ULL << from)) att &= g_line[ksq][from];
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, ROOK, type_of(mailbox_[to])));
        }
    }

    // Queens
    Bitboard queens = pieces_[us][QUEEN];
    while (queens) {
        const Square from = pop_lsb(queens);
        Bitboard att = queen_attacks(from, all_occ) & ~us_occ & check_mask;
        if (pinned & (1ULL << from)) att &= g_line[ksq][from];
        while (att) {
            const Square to = pop_lsb(att);
            out.push(Move(from, to, QUEEN, type_of(mailbox_[to])));
        }
    }
}

MoveList Board::generate_legal_moves() const noexcept {
    MoveList list;
    generate_legal_moves(list);
    return list;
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

bool Board::is_checkmate() const noexcept {
    if (!in_check()) return false;
    MoveList list;
    generate_legal_moves(list);
    return list.empty();
}

bool Board::is_stalemate() const noexcept {
    if (in_check()) return false;
    MoveList list;
    generate_legal_moves(list);
    return list.empty();
}

Result<Move> Board::parse_san(std::string_view raw_san) const {
    std::string_view san = trim_sv(raw_san);
    if (san.empty()) return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Empty SAN move.");

    while (!san.empty() &&
           (san.back() == '+' || san.back() == '#' || san.back() == '!' || san.back() == '?')) {
        san.remove_suffix(1);
    }
    if (san.empty()) return make_error(ErrorCode::SAN_INVALID_SYNTAX, "Malformed SAN token.", std::string(raw_san));

    MoveList legal;
    generate_legal_moves(legal);

    if (san == "O-O" || san == "0-0" || san == "o-o") {
        for (const Move& m : legal) if (m.flag() == MOVE_CASTLE_KS) return m;
        return make_error(ErrorCode::SAN_ILLEGAL_MOVE, "Kingside castling is not legal here.", to_fen());
    }
    if (san == "O-O-O" || san == "0-0-0" || san == "o-o-o") {
        for (const Move& m : legal) if (m.flag() == MOVE_CASTLE_QS) return m;
        return make_error(ErrorCode::SAN_ILLEGAL_MOVE, "Queenside castling is not legal here.", to_fen());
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
                          to_fen());
    }
    return make_error(ErrorCode::SAN_NO_LEGAL_MOVE, "No legal move matches SAN '" + std::string(raw_san) + "'.", to_fen());
}

std::string Board::move_to_san(Move m) {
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
            generate_legal_moves(legal);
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
    make_move(m, undo);
    if (in_check()) {
        MoveList replies;
        generate_legal_moves(replies);
        san.push_back(replies.empty() ? '#' : '+');
    }
    unmake_move(m, undo);

    return san;
}

Result<Move> Board::parse_uci(std::string_view uci) const {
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
    generate_legal_moves(legal);
    for (const Move& m : legal) {
        if (m.from() == from && m.to() == to && m.promotion() == promo) return m;
    }
    return make_error(ErrorCode::UCI_INVALID_MOVE, "Illegal UCI move '" + std::string(uci) + "'.", to_fen());
}

std::string Board::move_to_uci(Move m) {
    if (m.is_null()) return "0000";
    std::string s;
    s.reserve(5);
    s.push_back(static_cast<char>('a' + file_of(m.from())));
    s.push_back(static_cast<char>('1' + rank_of(m.from())));
    s.push_back(static_cast<char>('a' + file_of(m.to())));
    s.push_back(static_cast<char>('1' + rank_of(m.to())));
    if (m.is_promotion()) {
        s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(piece_type_to_san_char(m.promotion())))));
    }
    return s;
}

std::uint64_t perft(Board& board, int depth) {
    if (depth <= 0) return 1;
    MoveList moves;
    board.generate_legal_moves(moves);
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

Result<Move> play_san_move(Board& board, std::string_view san) {
    auto res = board.parse_san(san);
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
        auto res = board.parse_san(sans[i]);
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

int run_perft_benchmark(int depth, std::string_view fen, FastPrinter& out) {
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

ChunkedReader::~ChunkedReader() {
    close();
}

void ChunkedReader::close() noexcept {
    if (file_ != nullptr) { std::fclose(file_); file_ = nullptr; }
    memory_mode_ = false;
    memory_view_ = {};
    memory_offset_ = 0;
    head_ = 0;
    tail_ = 0;
    hit_eof_ = true;
}

Result<void> ChunkedReader::open_file(std::string_view path, std::size_t chunk_size) {
    close();
    file_path_ = std::string(path);
    file_ = std::fopen(file_path_.c_str(), "rb");
    if (!file_) {
        return make_error(ErrorCode::IO_FILE_NOT_FOUND, "Could not open file '" + file_path_ + "'.", file_path_);
    }

    if (std::fseek(file_, 0, SEEK_END) == 0) {
        const long sz = std::ftell(file_);
        total_bytes_ = (sz > 0) ? static_cast<std::uint64_t>(sz) : 0;
        std::fseek(file_, 0, SEEK_SET);
    } else {
        total_bytes_ = 0;
    }

    buffer_.resize(std::max<std::size_t>(chunk_size, 64));
    head_ = 0;
    tail_ = 0;
    hit_eof_ = false;
    bytes_read_ = 0;
    line_number_ = 1;
    column_number_ = 0;
    return Result<void>::success();
}

void ChunkedReader::open_memory(std::string_view data,
                                std::string_view virtual_name,
                                std::size_t chunk_size) {
    close();
    memory_mode_ = true;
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

bool ChunkedReader::refill() {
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

bool ChunkedReader::eof() const noexcept {
    return head_ >= tail_ && hit_eof_;
}

int ChunkedReader::peek_char() {
    if (head_ >= tail_ && !refill()) return -1;
    return static_cast<unsigned char>(buffer_[head_]);
}

int ChunkedReader::get_char() {
    if (head_ >= tail_ && !refill()) return -1;
    const unsigned char c = static_cast<unsigned char>(buffer_[head_++]);
    ++bytes_read_;
    if (c == '\n') { ++line_number_; column_number_ = 0; }
    else ++column_number_;
    return static_cast<int>(c);
}

bool ChunkedReader::next_line(std::string& out_line) {
    out_line.clear();
    bool got_any = false;

    while (true) {
        if (head_ >= tail_ && !refill()) break;
        const char* start = buffer_.data() + head_;
        const std::size_t rem = tail_ - head_;
        const void* nl = std::memchr(start, '\n', rem);
        if (nl != nullptr) {
            const std::size_t len = static_cast<const char*>(nl) - start;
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

void PgnStreamParser::skip_ws_and_bom() {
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

void PgnStreamParser::skip_line_comment() {
    while (true) {
        const int c = reader_.get_char();
        if (c == -1 || c == '\n') break;
    }
}

Result<void> PgnStreamParser::skip_brace_comment() {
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

Result<void> PgnStreamParser::skip_variation() {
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

Result<void> PgnStreamParser::parse_tag_pair(PgnGame& game) {
    const std::uint64_t tag_line = reader_.line_number();
    (void)reader_.get_char();

    while (reader_.peek_char() == ' ' || reader_.peek_char() == '\t') (void)reader_.get_char();

    std::string key;
    while (true) {
        const int c = reader_.peek_char();
        if (c == -1 || c == '\n' || c == ']') {
            return make_error(ErrorCode::PGN_MALFORMED_TAG, "Malformed PGN tag (missing value).",
                              key, {}, reader_.file_path(), tag_line);
        }
        if (c == ' ' || c == '\t' || c == '"') break;
        key.push_back(static_cast<char>(reader_.get_char()));
    }

    while (reader_.peek_char() == ' ' || reader_.peek_char() == '\t') (void)reader_.get_char();
    if (reader_.peek_char() != '"') {
        return make_error(ErrorCode::PGN_MALFORMED_TAG, "Expected '\"' for PGN tag '" + key + "'.",
                          key, {}, reader_.file_path(), tag_line);
    }
    (void)reader_.get_char();

    std::string val;
    while (true) {
        const int c = reader_.get_char();
        if (c == -1 || c == '\n') {
            return make_error(ErrorCode::PGN_MALFORMED_TAG, "Unterminated value in PGN tag '" + key + "'.",
                              key, {}, reader_.file_path(), tag_line);
        }
        if (c == '\\') { const int next = reader_.get_char(); if (next != -1) val.push_back(static_cast<char>(next)); }
        else if (c == '"') break;
        else val.push_back(static_cast<char>(c));
    }

    while (true) {
        const int c = reader_.get_char();
        if (c == ']') break;
        if (c == -1 || c == '\n') {
            return make_error(ErrorCode::PGN_MALFORMED_TAG, "Missing ']' in PGN tag '" + key + "'.",
                              key, {}, reader_.file_path(), tag_line);
        }
    }

    if (key == "FEN") game.starting_fen = val;
    game.tags[std::move(key)] = std::move(val);
    return Result<void>::success();
}

Result<bool> PgnStreamParser::next_game(PgnGame& out_game) {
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

    while (true) {
        skip_ws_and_bom();
        if (reader_.peek_char() == '[') {
            auto r = parse_tag_pair(out_game);
            if (!r) return r.error();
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
            const char stray = static_cast<char>(reader_.get_char());
            return make_error(ErrorCode::PGN_UNEXPECTED_TOKEN,
                              std::string("Unexpected '") + stray + "' in PGN movetext.",
                              {}, {}, reader_.file_path(), reader_.line_number(), reader_.column_number());
        }

        if (is_result_token(token)) { out_game.result = token; break; }

        const std::size_t dot_pos = token.find_last_of('.');
        if (dot_pos != std::string::npos) {
            std::string_view after = std::string_view(token).substr(dot_pos + 1);
            if (after.empty()) continue;
            if (is_result_token(after)) { out_game.result = std::string(after); break; }
            out_game.san_moves.emplace_back(after);
            continue;
        }

        bool all_digits = true;
        for (unsigned char ch : token) if (!std::isdigit(ch)) { all_digits = false; break; }
        if (all_digits) continue;

        out_game.san_moves.push_back(token);
    }

    if (out_game.result.empty()) out_game.result = out_game.tag("Result", "*");
    return !out_game.tags.empty() || !out_game.san_moves.empty() || !out_game.result.empty();
}

Result<std::vector<Move>> PgnStreamParser::replay_game(const PgnGame& game,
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

Result<EpdRecord> EpdStreamParser::parse_line(std::string_view line,
                                              std::string_view file_path,
                                              std::uint64_t line_num) {
    line = trim_sv(line);
    if (line.empty()) return make_error(ErrorCode::EPD_INVALID_SYNTAX, "Empty EPD line.", {}, {}, std::string(file_path), line_num);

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

    EpdRecord rec;
    rec.fen4 = std::string(line.substr(0, fen4_end));
    rec.line_number = line_num;

    std::string_view rest = trim_sv(line.substr(fen4_end));
    while (!rest.empty()) {
        bool in_quotes = false;
        std::size_t semi = std::string_view::npos;
        for (std::size_t k = 0; k < rest.size(); ++k) {
            if (rest[k] == '"' && (k == 0 || rest[k - 1] != '\\')) in_quotes = !in_quotes;
            else if (rest[k] == ';' && !in_quotes) { semi = k; break; }
        }

        std::string_view stmt = trim_sv(semi == std::string_view::npos ? rest : rest.substr(0, semi));
        if (!stmt.empty() && !std::isdigit(static_cast<unsigned char>(stmt[0]))) {
            std::size_t sp = 0;
            while (sp < stmt.size() && !std::isspace(static_cast<unsigned char>(stmt[sp]))) ++sp;
            std::string opcode(stmt.substr(0, sp));
            std::string_view operand = trim_sv(stmt.substr(sp));
            if (operand.size() >= 2 && operand.front() == '"' && operand.back() == '"') {
                operand = operand.substr(1, operand.size() - 2);
            }
            if (opcode == "c9") rec.wdl = std::string(operand);
            rec.ops[std::move(opcode)] = std::string(operand);
        }

        if (semi == std::string_view::npos) break;
        rest = trim_sv(rest.substr(semi + 1));
    }

    return rec;
}

Result<EpdRecord> EpdStreamParser::parse_book_line(std::string_view line,
                                                   std::string_view file_path,
                                                   std::uint64_t line_num) {
    line = trim_sv(line);
    if (line.empty()) return make_error(ErrorCode::EPD_INVALID_SYNTAX, "Empty EPD line.", {}, {}, std::string(file_path), line_num);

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

    std::string_view tail = trim_sv(line.substr(fen4_end));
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

    EpdRecord rec;
    rec.fen4 = std::string(line.substr(0, fen4_end));
    rec.wdl = std::string(wdl);
    rec.ops["c9"] = rec.wdl;
    rec.line_number = line_num;
    return rec;
}

Result<bool> EpdStreamParser::next_record(EpdRecord& out_record) {
    while (reader_.next_line(line_buf_)) {
        const std::uint64_t lnum = reader_.line_number() > 1 ? reader_.line_number() - 1 : 1;
        const std::string_view sv = trim_sv(line_buf_);
        if (sv.empty() || sv[0] == '#') continue;
        auto res = parse_line(sv, reader_.file_path(), lnum);
        if (!res) return res.error();
        out_record = std::move(res.value());
        return true;
    }
    return false;
}

Result<bool> EpdStreamParser::next_book_record(EpdRecord& out_record) {
    while (reader_.next_line(line_buf_)) {
        const std::uint64_t lnum = reader_.line_number() > 1 ? reader_.line_number() - 1 : 1;
        const std::string_view sv = trim_sv(line_buf_);
        if (sv.empty()) continue;
        auto res = parse_book_line(sv, reader_.file_path(), lnum);
        if (!res) return res.error();
        out_record = std::move(res.value());
        return true;
    }
    return false;
}

Result<bool> SanStreamParser::next_line_moves(SanLineRecord& out_record) {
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