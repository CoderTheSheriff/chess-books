#ifndef BITBOARD_H
#define BITBOARD_H

#include "../utils/error_handling.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace chess_books {

enum Color : std::uint8_t {
    WHITE = 0,
    BLACK = 1,
    COLOR_NONE = 2
};

constexpr Color operator~(Color c) noexcept {
    return static_cast<Color>(static_cast<std::uint8_t>(c) ^ 1U);
}

enum PieceType : std::uint8_t {
    PAWN   = 0,
    KNIGHT = 1,
    BISHOP = 2,
    ROOK   = 3,
    QUEEN  = 4,
    KING   = 5,
    PIECE_TYPE_NONE = 6
};

enum Piece : std::uint8_t {
    W_PAWN = 0, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
    B_PAWN = 6, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING,
    NO_PIECE = 12
};

using Bitboard = std::uint64_t;
using Square   = std::uint8_t;

inline constexpr Square SQ_NONE = 64;

constexpr int file_of(Square sq) noexcept { return static_cast<int>(sq & 7U); }
constexpr int rank_of(Square sq) noexcept { return static_cast<int>(sq >> 3U); }
constexpr Square make_square(int file, int rank) noexcept {
    return static_cast<Square>((rank << 3) | file);
}
constexpr Piece make_piece(Color c, PieceType pt) noexcept {
    return static_cast<Piece>(static_cast<std::uint8_t>(c) * 6U + static_cast<std::uint8_t>(pt));
}
constexpr Color color_of(Piece p) noexcept {
    return p < 6 ? WHITE : (p < 12 ? BLACK : COLOR_NONE);
}
constexpr PieceType type_of(Piece p) noexcept {
    return p < 12 ? static_cast<PieceType>(p % 6) : PIECE_TYPE_NONE;
}

constexpr int popcount64(Bitboard bb) noexcept { return std::popcount(bb); }
constexpr Square lsb(Bitboard bb) noexcept { return static_cast<Square>(std::countr_zero(bb)); }
constexpr Square msb(Bitboard bb) noexcept { return static_cast<Square>(63 - std::countl_zero(bb)); }
constexpr Square pop_lsb(Bitboard& bb) noexcept {
    const Square sq = lsb(bb);
    bb &= bb - 1;
    return sq;
}

enum CastlingRight : std::uint8_t {
    NO_CASTLING  = 0,
    WK_CASTLE    = 1 << 0,
    WQ_CASTLE    = 1 << 1,
    BK_CASTLE    = 1 << 2,
    BQ_CASTLE    = 1 << 3,
    ALL_CASTLING = 0x0F
};

enum MoveFlag : std::uint8_t {
    MOVE_NORMAL      = 0,
    MOVE_DOUBLE_PUSH = 1,
    MOVE_EN_PASSANT  = 2,
    MOVE_CASTLE_KS   = 3,
    MOVE_CASTLE_QS   = 4
};

struct Move {
    std::uint32_t raw = 0;

    constexpr Move() noexcept = default;
    constexpr Move(Square from,
                   Square to,
                   PieceType moved,
                   PieceType captured = PIECE_TYPE_NONE,
                   PieceType promo = PIECE_TYPE_NONE,
                   MoveFlag flag = MOVE_NORMAL) noexcept
        : raw(static_cast<std::uint32_t>(from) |
              (static_cast<std::uint32_t>(to) << 6) |
              (static_cast<std::uint32_t>(moved) << 12) |
              (static_cast<std::uint32_t>(captured) << 15) |
              (static_cast<std::uint32_t>(promo) << 18) |
              (static_cast<std::uint32_t>(flag) << 21)) {}

    [[nodiscard]] constexpr bool is_null() const noexcept { return raw == 0; }
    [[nodiscard]] constexpr Square from() const noexcept { return static_cast<Square>(raw & 0x3FU); }
    [[nodiscard]] constexpr Square to() const noexcept { return static_cast<Square>((raw >> 6) & 0x3FU); }
    [[nodiscard]] constexpr PieceType moved() const noexcept { return static_cast<PieceType>((raw >> 12) & 0x7U); }
    [[nodiscard]] constexpr PieceType captured() const noexcept { return static_cast<PieceType>((raw >> 15) & 0x7U); }
    [[nodiscard]] constexpr PieceType promotion() const noexcept { return static_cast<PieceType>((raw >> 18) & 0x7U); }
    [[nodiscard]] constexpr MoveFlag flag() const noexcept { return static_cast<MoveFlag>((raw >> 21) & 0x7U); }

    [[nodiscard]] constexpr bool is_capture() const noexcept {
        return captured() != PIECE_TYPE_NONE || flag() == MOVE_EN_PASSANT;
    }
    [[nodiscard]] constexpr bool is_promotion() const noexcept {
        return promotion() != PIECE_TYPE_NONE;
    }
    [[nodiscard]] constexpr bool is_castle() const noexcept {
        return flag() == MOVE_CASTLE_KS || flag() == MOVE_CASTLE_QS;
    }

    constexpr bool operator==(const Move& o) const noexcept { return raw == o.raw; }
    constexpr bool operator!=(const Move& o) const noexcept { return raw != o.raw; }
};

struct MoveList {
    std::array<Move, 256> moves{};
    std::size_t count = 0;

    void clear() noexcept { count = 0; }
    void push(Move m) noexcept { moves[count++] = m; }
    [[nodiscard]] std::size_t size() const noexcept { return count; }
    [[nodiscard]] bool empty() const noexcept { return count == 0; }
    [[nodiscard]] const Move* begin() const noexcept { return moves.data(); }
    [[nodiscard]] const Move* end() const noexcept { return moves.data() + count; }
    [[nodiscard]] Move operator[](std::size_t i) const noexcept { return moves[i]; }
};

struct StateUndo {
    std::uint64_t hash = 0;
    std::uint8_t castling_rights = 0;
    Square ep_square = SQ_NONE;
    std::uint16_t halfmove_clock = 0;
};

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

extern Bitboard g_knight_attacks[64];
extern Bitboard g_king_attacks[64];
extern Bitboard g_pawn_attacks[2][64];
extern Bitboard g_rays[8][64];
extern Bitboard g_between[64][64];
extern Bitboard g_line[64][64];

void init_bitboards() noexcept;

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

[[nodiscard]] bool is_valid_wdl(std::string_view wdl) noexcept;

class Board {
public:
    static constexpr std::string_view STARTPOS_FEN =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    Board();

    void reset();
    [[nodiscard]] Result<void> set_fen(std::string_view fen);

    // fixes stale castling bits and impossible ep squares after fen load
    void sanitize_state() noexcept;

    [[nodiscard]] std::string to_fen() const;
    [[nodiscard]] std::string to_epd() const;
    [[nodiscard]] std::string to_book_epd(std::string_view wdl) const;
    void append_fen(Writer& out) const;
    void append_epd(Writer& out) const;
    void append_book_epd(Writer& out, std::string_view wdl) const;
    void print_ascii(Writer& out = out_stream()) const;

    void make_move(Move m, StateUndo& undo) noexcept;
    void unmake_move(Move m, const StateUndo& undo) noexcept;

    [[nodiscard]] Bitboard attackers_to(Square sq, Color by, Bitboard occ) const noexcept;
    [[nodiscard]] bool is_square_attacked_occ(Square sq, Color by, Bitboard occ) const noexcept;
    [[nodiscard]] bool is_square_attacked(Square sq, Color by) const noexcept;
    [[nodiscard]] bool in_check() const noexcept;
    [[nodiscard]] bool in_check(Color c) const noexcept;
    [[nodiscard]] bool is_insufficient_material() const noexcept;
    [[nodiscard]] bool is_fifty_move_draw() const noexcept { return halfmove_clock_ >= 100; }

    [[nodiscard]] Color side_to_move() const noexcept { return side_; }
    [[nodiscard]] std::uint8_t castling_rights() const noexcept { return castling_; }
    [[nodiscard]] Square ep_square() const noexcept { return ep_square_; }
    [[nodiscard]] std::uint16_t halfmove_clock() const noexcept { return halfmove_clock_; }
    [[nodiscard]] std::uint16_t fullmove_number() const noexcept { return fullmove_number_; }
    [[nodiscard]] std::uint64_t hash() const noexcept { return hash_; }

    [[nodiscard]] Piece piece_on(Square sq) const noexcept { return mailbox_[sq]; }
    [[nodiscard]] Bitboard pieces(Color c, PieceType pt) const noexcept { return pieces_[c][pt]; }
    [[nodiscard]] Bitboard occupancy(Color c) const noexcept { return occ_[c]; }
    [[nodiscard]] Bitboard occupancy_all() const noexcept { return occ_[2]; }
    [[nodiscard]] Square king_square(Color c) const noexcept;

    [[nodiscard]] int total_piece_count() const noexcept;
    [[nodiscard]] int piece_count(Color c, PieceType pt) const noexcept;
    [[nodiscard]] int material_balance() const noexcept;

    [[nodiscard]] static std::string move_to_uci(Move m);

private:
    struct EmptyTag {};
    explicit Board(EmptyTag) noexcept;

    void clear_board() noexcept;
    void put_piece(Piece p, Square sq) noexcept;
    void remove_piece(Square sq) noexcept;
    void move_piece(Square from, Square to) noexcept;
    void recompute_hash() noexcept;

    Bitboard pieces_[2][6]{};
    Bitboard occ_[3]{};
    std::array<Piece, 64> mailbox_{};
    Color side_ = WHITE;
    std::uint8_t castling_ = NO_CASTLING;
    Square ep_square_ = SQ_NONE;
    std::uint16_t halfmove_clock_ = 0;
    std::uint16_t fullmove_number_ = 1;
    std::uint64_t hash_ = 0;
};

}  // namespace chess_books

#endif  // #ifndef BITBOARD_H