#ifndef MOVEGEN_H
#define MOVEGEN_H

#include "bitboard.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace chess_books {

void generate_legal_moves(const Board& board, MoveList& out) noexcept;
[[nodiscard]] MoveList generate_legal_moves(const Board& board) noexcept;

[[nodiscard]] bool is_checkmate(const Board& board) noexcept;
[[nodiscard]] bool is_stalemate(const Board& board) noexcept;

[[nodiscard]] Result<Move> parse_san(const Board& board, std::string_view san);
[[nodiscard]] std::string move_to_san(Board& board, Move m);
[[nodiscard]] Result<Move> parse_uci(const Board& board, std::string_view uci);

[[nodiscard]] Result<Move> play_san_move(Board& board, std::string_view san);
[[nodiscard]] Result<std::vector<Move>> play_san_sequence(Board& board, const std::vector<std::string>& sans);
[[nodiscard]] Result<Board> validate_fen_position(std::string_view fen);

[[nodiscard]] std::uint64_t perft(Board& board, int depth);
int run_perft_benchmark(int depth, std::string_view fen = Board::STARTPOS_FEN, Writer& out = out_stream());

// chunked buffered file reader
class FileReader {
public:
    static constexpr std::size_t DEFAULT_CHUNK_SIZE = 4 * 1024 * 1024;

    FileReader() = default;
    ~FileReader();

    FileReader(const FileReader&) = delete;
    FileReader& operator=(const FileReader&) = delete;

    [[nodiscard]] Result<void> open_file(std::string_view path,
                                         std::size_t chunk_size = DEFAULT_CHUNK_SIZE,
                                         bool allow_binary = false);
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
    bool stripped_bom_ = false;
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

class PgnParser {
public:
    explicit PgnParser(FileReader& reader) : reader_(reader) {}

    [[nodiscard]] Result<bool> next_game(PgnGame& out_game);
    [[nodiscard]] static Result<std::vector<Move>> replay_game(const PgnGame& game,
                                                               Board& out_final_board,
                                                               std::string_view file_path = {});

private:
    void skip_ws_and_bom();
    Result<void> skip_brace_comment();
    Result<void> skip_variation();
    void skip_line_comment();
    void parse_tag_pair(PgnGame& game);

    FileReader& reader_;
};

// zero-alloc epd line slice used on hot paths
struct EpdView {
    std::string_view fen4;
    std::string_view wdl;
    std::optional<int> ce;
    std::uint64_t line_number = 0;
    bool had_c9 = false;
};

struct EpdRecord {
    std::string fen4;
    std::string wdl;
    std::unordered_map<std::string, std::string> ops;
    std::uint64_t line_number = 0;

    [[nodiscard]] bool has_op(std::string_view key) const;
    [[nodiscard]] std::string op(std::string_view key, std::string_view fallback = {}) const;
};

class EpdParser {
public:
    explicit EpdParser(FileReader& reader) : reader_(reader) {}

    // fast zero-alloc readers, views stay valid until next call
    [[nodiscard]] Result<bool> next_view(EpdView& out_view);
    [[nodiscard]] Result<bool> next_book_view(EpdView& out_view);

    [[nodiscard]] Result<bool> next_record(EpdRecord& out_record);
    [[nodiscard]] Result<bool> next_book_record(EpdRecord& out_record);

    [[nodiscard]] static Result<EpdView> parse_line_view(std::string_view line,
                                                         std::string_view file_path = {},
                                                         std::uint64_t line_num = 0);
    [[nodiscard]] static Result<EpdView> parse_book_line_view(std::string_view line,
                                                              std::string_view file_path = {},
                                                              std::uint64_t line_num = 0);

    [[nodiscard]] static Result<EpdRecord> parse_line(std::string_view line,
                                                      std::string_view file_path = {},
                                                      std::uint64_t line_num = 0);
    [[nodiscard]] static Result<EpdRecord> parse_book_line(std::string_view line,
                                                           std::string_view file_path = {},
                                                           std::uint64_t line_num = 0);

private:
    FileReader& reader_;
    std::string line_buf_;
};

struct SanLineRecord {
    std::vector<std::string> san_moves;
    std::string result;
    std::uint64_t line_number = 0;
};

class SanParser {
public:
    explicit SanParser(FileReader& reader) : reader_(reader) {}

    [[nodiscard]] Result<bool> next_line_moves(SanLineRecord& out_record);

private:
    FileReader& reader_;
    std::string line_buf_;
};

}  // namespace chess_books

#endif  // #ifndef MOVEGEN_H