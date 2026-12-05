#ifndef ERROR_HANDLING_H
#define ERROR_HANDLING_H

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace chess_books::ANSI {

inline constexpr std::string_view RESET        = "\033[0m";
inline constexpr std::string_view BOLD         = "\033[1m";
inline constexpr std::string_view DIM          = "\033[2m";
inline constexpr std::string_view UNDERLINE    = "\033[4m";

inline constexpr std::string_view RED          = "\033[31m";
inline constexpr std::string_view GREEN        = "\033[32m";
inline constexpr std::string_view YELLOW       = "\033[33m";
inline constexpr std::string_view BLUE         = "\033[34m";
inline constexpr std::string_view MAGENTA      = "\033[35m";
inline constexpr std::string_view CYAN         = "\033[36m";
inline constexpr std::string_view WHITE        = "\033[37m";

inline constexpr std::string_view BOLD_RED     = "\033[1;31m";
inline constexpr std::string_view BOLD_GREEN   = "\033[1;32m";
inline constexpr std::string_view BOLD_YELLOW  = "\033[1;33m";
inline constexpr std::string_view BOLD_BLUE    = "\033[1;34m";
inline constexpr std::string_view BOLD_MAGENTA = "\033[1;35m";
inline constexpr std::string_view BOLD_CYAN    = "\033[1;36m";
inline constexpr std::string_view BOLD_WHITE   = "\033[1;37m";

}  // namespace chess_books::ANSI

namespace chess_books {

enum class ErrorCode : int {
    OK = 0,

    // cli
    CLI_UNKNOWN_COMMAND   = 100,
    CLI_MISSING_ARGUMENT  = 101,
    CLI_INVALID_ARGUMENT  = 102,
    CLI_INVALID_FLAG      = 103,

    // io
    IO_FILE_NOT_FOUND     = 200,
    IO_OPEN_FAILED        = 201,
    IO_READ_FAILED        = 202,
    IO_WRITE_FAILED       = 203,
    IO_EMPTY_FILE         = 204,
    IO_PERMISSION_DENIED  = 205,
    IO_IS_DIRECTORY       = 206,
    IO_BINARY_FILE        = 207,
    IO_DISK_FULL          = 208,

    // fen / epd
    FEN_INVALID_FORMAT    = 300,
    FEN_INVALID_BOARD     = 301,
    FEN_INVALID_SIDE      = 302,
    FEN_INVALID_CASTLING  = 303,
    FEN_INVALID_EP        = 304,
    FEN_INVALID_COUNTERS  = 305,
    FEN_ILLEGAL_POSITION  = 306,
    EPD_INVALID_SYNTAX    = 307,
    EPD_INVALID_C9_WDL    = 308,

    // moves
    SAN_INVALID_SYNTAX    = 400,
    SAN_AMBIGUOUS_MOVE    = 401,
    SAN_ILLEGAL_MOVE      = 402,
    SAN_NO_LEGAL_MOVE     = 403,
    UCI_INVALID_MOVE      = 404,

    // pgn
    PGN_MALFORMED_TAG      = 500,
    PGN_UNCLOSED_COMMENT   = 501,
    PGN_UNCLOSED_VARIATION = 502,
    PGN_UNEXPECTED_TOKEN   = 503,
    PGN_NO_GAMES_FOUND     = 504,

    // filters and naming
    FILTER_INVALID_RANGE   = 600,
    FILTER_INVALID_RULE    = 601,
    NAMING_INVALID_PATTERN = 602,
    NAMING_INVALID_COUNT   = 603,
    NAMING_TIER_MISMATCH   = 604,

    UPDATE_FAILED          = 900,
    INTERNAL_ERROR         = 999
};

enum class LogLevel : std::uint8_t {
    DEBUG = 0,
    INFO,
    SUCCESS,
    HINT,
    WARNING,
    ERROR,
    FATAL
};

struct ErrorInfo {
    ErrorCode code = ErrorCode::OK;
    std::string message;
    std::string context;
    std::string hint;
    std::string file_path;
    std::uint64_t line = 0;
    std::uint32_t column = 0;

    [[nodiscard]] bool ok() const noexcept { return code == ErrorCode::OK; }
    explicit operator bool() const noexcept { return !ok(); }
};

template <typename T>
class Result {
public:
    Result(const T& value) : value_(value), has_value_(true) {}
    Result(T&& value) : value_(std::move(value)), has_value_(true) {}
    Result(ErrorInfo err) : error_(std::move(err)), has_value_(false) {}

    [[nodiscard]] bool ok() const noexcept { return has_value_; }
    explicit operator bool() const noexcept { return has_value_; }

    [[nodiscard]] T& value() noexcept { return value_; }
    [[nodiscard]] const T& value() const noexcept { return value_; }
    [[nodiscard]] const ErrorInfo& error() const noexcept { return error_; }
    [[nodiscard]] ErrorCode code() const noexcept {
        return has_value_ ? ErrorCode::OK : error_.code;
    }

private:
    T value_{};
    ErrorInfo error_{};
    bool has_value_ = false;
};

template <>
class Result<void> {
public:
    Result() : has_value_(true) {}
    Result(ErrorInfo err) : error_(std::move(err)), has_value_(false) {}

    static Result<void> success() noexcept { return Result<void>(); }

    [[nodiscard]] bool ok() const noexcept { return has_value_; }
    explicit operator bool() const noexcept { return has_value_; }
    [[nodiscard]] const ErrorInfo& error() const noexcept { return error_; }
    [[nodiscard]] ErrorCode code() const noexcept {
        return has_value_ ? ErrorCode::OK : error_.code;
    }

private:
    ErrorInfo error_{};
    bool has_value_ = true;
};

[[nodiscard]] std::string_view error_code_tag(ErrorCode code) noexcept;
[[nodiscard]] std::string_view error_code_name(ErrorCode code) noexcept;
[[nodiscard]] std::string_view default_hint(ErrorCode code) noexcept;

[[nodiscard]] ErrorInfo make_error(ErrorCode code,
                                   std::string message,
                                   std::string context = {},
                                   std::string hint = {},
                                   std::string file_path = {},
                                   std::uint64_t line = 0,
                                   std::uint32_t column = 0);

void set_color_enabled(bool enabled) noexcept;
[[nodiscard]] bool is_color_enabled(bool for_stderr = false) noexcept;
void set_min_log_level(LogLevel level) noexcept;
[[nodiscard]] LogLevel get_min_log_level() noexcept;

// buffered fd writer, avoids iostream overhead
class Writer {
public:
    static constexpr std::size_t DEFAULT_BUFFER_SIZE = 524288;

    explicit Writer(std::FILE* stream = stdout,
                    std::size_t buffer_size = DEFAULT_BUFFER_SIZE,
                    bool color_enabled = true);
    ~Writer();

    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    Writer(Writer&&) noexcept;
    Writer& operator=(Writer&&) noexcept;

    [[nodiscard]] Result<void> open_file(std::string_view path,
                                         std::size_t buffer_size = DEFAULT_BUFFER_SIZE);
    void close() noexcept;

    void set_color(bool enabled) noexcept { color_enabled_ = enabled; }
    [[nodiscard]] bool color_enabled() const noexcept { return color_enabled_; }
    [[nodiscard]] std::uint64_t bytes_written() const noexcept { return bytes_written_; }
    [[nodiscard]] bool has_error() const noexcept { return write_err_ != 0; }
    [[nodiscard]] int last_errno() const noexcept { return write_err_; }

    inline void append_char(char c) {
        if (pos_ >= cap_) [[unlikely]] flush();
        buf_[pos_++] = c;
    }

    inline void append(std::string_view text) {
        const std::size_t len = text.size();
        if (len == 0) return;
        if (pos_ + len <= cap_) [[likely]] {
            std::memcpy(buf_ + pos_, text.data(), len);
            pos_ += len;
            return;
        }
        append_slow(text.data(), len);
    }

    inline void newline() { append_char('\n'); }
    inline void append_line(std::string_view text = {}) {
        append(text);
        append_char('\n');
    }

    void append_repeat(char c, std::size_t count);
    void append_uint(std::uint64_t value);
    void append_int(std::int64_t value);
    void append_double(double value, int precision = 1);
    void append_colored(std::string_view color, std::string_view text);

    void flush();

private:
    void append_slow(const char* data, std::size_t len);
    void write_fd_all(const char* data, std::size_t len) noexcept;

    int fd_ = -1;
    bool owns_fd_ = false;
    int write_err_ = 0;
    std::vector<char> storage_;
    char* buf_ = nullptr;
    std::size_t cap_ = 0;
    std::size_t pos_ = 0;
    std::uint64_t bytes_written_ = 0;
    bool color_enabled_ = true;
};

Writer& out_stream();
Writer& err_stream();

void print_error(const ErrorInfo& err, Writer& out = err_stream());
void print_error(ErrorCode code,
                 std::string_view message,
                 std::string_view hint = {},
                 Writer& out = err_stream());
void print_warning(std::string_view message,
                   std::string_view hint = {},
                   Writer& out = err_stream());
void print_info(std::string_view message, Writer& out = out_stream());
void print_success(std::string_view message, Writer& out = out_stream());
void print_hint(std::string_view message, Writer& out = err_stream());
void print_debug(std::string_view message, Writer& out = err_stream());

void print_progress(std::string_view label,
                    std::uint64_t bytes_done,
                    std::uint64_t total_bytes,
                    std::uint64_t items_processed,
                    bool finished = false,
                    Writer& out = err_stream());

}  // namespace chess_books

#endif  // #ifndef ERROR_HANDLING_H