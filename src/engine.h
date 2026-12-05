#ifndef ENGINE_H
#define ENGINE_H

#include "utils/error_handling.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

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

[[nodiscard]] bool is_valid_wdl(std::string_view wdl) noexcept;

class Board {
public:
    static constexpr std::string_view STARTPOS_FEN =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    Board();

    void reset();
    [[nodiscard]] Result<void> set_fen(std::string_view fen);

    [[nodiscard]] std::string to_fen() const;
    [[nodiscard]] std::string to_epd() const;
    [[nodiscard]] std::string to_book_epd(std::string_view wdl) const;
    void append_fen(FastPrinter& out) const;
    void append_epd(FastPrinter& out) const;
    void append_book_epd(FastPrinter& out, std::string_view wdl) const;
    void print_ascii(FastPrinter& out = fast_out()) const;

    // Direct pin/checkmask legal move gen (const, zero make/unmake overhead)
    void generate_legal_moves(MoveList& out) const noexcept;
    [[nodiscard]] MoveList generate_legal_moves() const noexcept;

    void make_move(Move m, StateUndo& undo) noexcept;
    void unmake_move(Move m, const StateUndo& undo) noexcept;

    [[nodiscard]] bool is_square_attacked(Square sq, Color by) const noexcept;
    [[nodiscard]] bool in_check() const noexcept;
    [[nodiscard]] bool in_check(Color c) const noexcept;
    [[nodiscard]] bool is_checkmate() const noexcept;
    [[nodiscard]] bool is_stalemate() const noexcept;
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

    [[nodiscard]] Result<Move> parse_san(std::string_view san) const;
    [[nodiscard]] std::string move_to_san(Move m);
    [[nodiscard]] Result<Move> parse_uci(std::string_view uci) const;
    [[nodiscard]] static std::string move_to_uci(Move m);

private:
    struct EmptyTag {};
    explicit Board(EmptyTag) noexcept;

    void clear_board() noexcept;
    void put_piece(Piece p, Square sq) noexcept;
    void remove_piece(Square sq) noexcept;
    void move_piece(Square from, Square to) noexcept;
    void recompute_hash() noexcept;
    [[nodiscard]] Bitboard attackers_to(Square sq, Color by, Bitboard occ) const noexcept;
    [[nodiscard]] bool is_square_attacked_occ(Square sq, Color by, Bitboard occ) const noexcept;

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

// Handy helpers for main.cpp, validate.cpp, and converters
[[nodiscard]] std::uint64_t perft(Board& board, int depth);
[[nodiscard]] Result<Move> play_san_move(Board& board, std::string_view san);
[[nodiscard]] Result<std::vector<Move>> play_san_sequence(Board& board, const std::vector<std::string>& sans);
[[nodiscard]] Result<Board> validate_fen_position(std::string_view fen);
int run_perft_benchmark(int depth, std::string_view fen = Board::STARTPOS_FEN, FastPrinter& out = fast_out());

class ChunkedReader {
public:
    static constexpr std::size_t DEFAULT_CHUNK_SIZE = 4 * 1024 * 1024;

    ChunkedReader() = default;
    ~ChunkedReader();

    ChunkedReader(const ChunkedReader&) = delete;
    ChunkedReader& operator=(const ChunkedReader&) = delete;

    [[nodiscard]] Result<void> open_file(std::string_view path,
                                         std::size_t chunk_size = DEFAULT_CHUNK_SIZE);
    void open_memory(std::string_view data,
                     std::string_view virtual_name = "<memory>",
                     std::size_t chunk_size = DEFAULT_CHUNK_SIZE);
    void close() noexcept;

    [[nodiscard]] bool is_open() const noexcept { return file_ != nullptr || memory_mode_; }
    [[nodiscard]] bool eof() const noexcept;

    [[nodiscard]] int peek_char();
    [[nodiscard]] int get_char();
    [[nodiscard]] bool next_line(std::string& out_line);

    [[nodiscard]] const std::string& file_path() const noexcept { return file_path_; }
    [[nodiscard]] std::uint64_t bytes_read() const noexcept { return bytes_read_; }
    [[nodiscard]] std::uint64_t total_bytes() const noexcept { return total_bytes_; }
    [[nodiscard]] std::uint64_t line_number() const noexcept { return line_number_; }
    [[nodiscard]] std::uint32_t column_number() const noexcept { return column_number_; }

private:
    bool refill();

    std::FILE* file_ = nullptr;
    bool memory_mode_ = false;
    std::string_view memory_view_;
    std::size_t memory_offset_ = 0;

    std::string file_path_;
    std::vector<char> buffer_;
    std::size_t head_ = 0;
    std::size_t tail_ = 0;
    bool hit_eof_ = false;

    std::uint64_t bytes_read_ = 0;
    std::uint64_t total_bytes_ = 0;
    std::uint64_t line_number_ = 1;
    std::uint32_t column_number_ = 0;
};

struct PgnGame {
    std::unordered_map<std::string, std::string> tags;
    std::vector<std::string> san_moves;
    std::string result;
    std::string starting_fen;
    std::uint64_t start_line = 0;

    void clear();
    [[nodiscard]] std::string tag(std::string_view key, std::string_view fallback = {}) const;
};

class PgnStreamParser {
public:
    explicit PgnStreamParser(ChunkedReader& reader) : reader_(reader) {}

    [[nodiscard]] Result<bool> next_game(PgnGame& out_game);
    [[nodiscard]] static Result<std::vector<Move>> replay_game(const PgnGame& game,
                                                               Board& out_final_board,
                                                               std::string_view file_path = {});

private:
    void skip_ws_and_bom();
    Result<void> skip_brace_comment();
    Result<void> skip_variation();
    void skip_line_comment();
    Result<void> parse_tag_pair(PgnGame& game);

    ChunkedReader& reader_;
};

struct EpdRecord {
    std::string fen4;
    std::string wdl;
    std::unordered_map<std::string, std::string> ops;
    std::uint64_t line_number = 0;

    [[nodiscard]] bool has_op(std::string_view key) const;
    [[nodiscard]] std::string op(std::string_view key, std::string_view fallback = {}) const;
};

class EpdStreamParser {
public:
    explicit EpdStreamParser(ChunkedReader& reader) : reader_(reader) {}

    [[nodiscard]] Result<bool> next_record(EpdRecord& out_record);
    [[nodiscard]] Result<bool> next_book_record(EpdRecord& out_record);

    [[nodiscard]] static Result<EpdRecord> parse_line(std::string_view line,
                                                      std::string_view file_path = {},
                                                      std::uint64_t line_num = 0);
    [[nodiscard]] static Result<EpdRecord> parse_book_line(std::string_view line,
                                                           std::string_view file_path = {},
                                                           std::uint64_t line_num = 0);

private:
    ChunkedReader& reader_;
    std::string line_buf_;
};

struct SanLineRecord {
    std::vector<std::string> san_moves;
    std::string result;
    std::uint64_t line_number = 0;
};

class SanStreamParser {
public:
    explicit SanStreamParser(ChunkedReader& reader) : reader_(reader) {}

    [[nodiscard]] Result<bool> next_line_moves(SanLineRecord& out_record);

private:
    ChunkedReader& reader_;
    std::string line_buf_;
};

}  // namespace chess_books

#endif  // #ifndef ENGINE_H