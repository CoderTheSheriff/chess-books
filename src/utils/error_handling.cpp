#include "error_handling.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <io.h>
#define CB_ISATTY(fd) _isatty(fd)
#define CB_FILENO(f) _fileno(f)
#define CB_WRITE(fd, buf, n) _write(fd, buf, static_cast<unsigned int>(n))
#define CB_CLOSE(fd) _close(fd)
#else
#include <unistd.h>
#define CB_ISATTY(fd) isatty(fd)
#define CB_FILENO(f) fileno(f)
#define CB_WRITE(fd, buf, n) ::write(fd, buf, n)
#define CB_CLOSE(fd) ::close(fd)
#endif

namespace chess_books {

namespace {

// -1 auto, 0 off, 1 on
std::atomic<int> g_color_override{-1};
std::atomic<std::uint8_t> g_min_log_level{static_cast<std::uint8_t>(LogLevel::INFO)};

alignas(64) constexpr char DIGIT_PAIRS[201] =
    "0001020304050607080910111213141516171819"
    "2021222324252627282930313233343536373839"
    "4041424344454647484950515253545556575859"
    "6061626364656667686970717273747576777879"
    "8081828384858687888990919293949596979899";

bool detect_tty_color(std::FILE* stream) noexcept {
    if (std::getenv("NO_COLOR") != nullptr) return false;
    const char* force = std::getenv("FORCE_COLOR");
    if (force != nullptr && force[0] != '\0' && force[0] != '0') return true;
    const char* term = std::getenv("TERM");
    if (term != nullptr && std::strcmp(term, "dumb") == 0) return false;
    return stream != nullptr && CB_ISATTY(CB_FILENO(stream)) != 0;
}

}  // namespace

std::string_view error_code_tag(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::OK:                     return "E000";
        case ErrorCode::CLI_UNKNOWN_COMMAND:    return "E100";
        case ErrorCode::CLI_MISSING_ARGUMENT:   return "E101";
        case ErrorCode::CLI_INVALID_ARGUMENT:   return "E102";
        case ErrorCode::CLI_INVALID_FLAG:       return "E103";

        case ErrorCode::IO_FILE_NOT_FOUND:      return "E200";
        case ErrorCode::IO_OPEN_FAILED:         return "E201";
        case ErrorCode::IO_READ_FAILED:         return "E202";
        case ErrorCode::IO_WRITE_FAILED:        return "E203";
        case ErrorCode::IO_EMPTY_FILE:          return "E204";
        case ErrorCode::IO_PERMISSION_DENIED:   return "E205";
        case ErrorCode::IO_IS_DIRECTORY:        return "E206";
        case ErrorCode::IO_BINARY_FILE:         return "E207";
        case ErrorCode::IO_DISK_FULL:           return "E208";

        case ErrorCode::FEN_INVALID_FORMAT:     return "E300";
        case ErrorCode::FEN_INVALID_BOARD:      return "E301";
        case ErrorCode::FEN_INVALID_SIDE:       return "E302";
        case ErrorCode::FEN_INVALID_CASTLING:   return "E303";
        case ErrorCode::FEN_INVALID_EP:         return "E304";
        case ErrorCode::FEN_INVALID_COUNTERS:   return "E305";
        case ErrorCode::FEN_ILLEGAL_POSITION:   return "E306";
        case ErrorCode::EPD_INVALID_SYNTAX:     return "E307";
        case ErrorCode::EPD_INVALID_C9_WDL:     return "E308";

        case ErrorCode::SAN_INVALID_SYNTAX:     return "E400";
        case ErrorCode::SAN_AMBIGUOUS_MOVE:     return "E401";
        case ErrorCode::SAN_ILLEGAL_MOVE:       return "E402";
        case ErrorCode::SAN_NO_LEGAL_MOVE:      return "E403";
        case ErrorCode::UCI_INVALID_MOVE:       return "E404";

        case ErrorCode::PGN_MALFORMED_TAG:      return "E500";
        case ErrorCode::PGN_UNCLOSED_COMMENT:   return "E501";
        case ErrorCode::PGN_UNCLOSED_VARIATION: return "E502";
        case ErrorCode::PGN_UNEXPECTED_TOKEN:   return "E503";
        case ErrorCode::PGN_NO_GAMES_FOUND:     return "E504";

        case ErrorCode::FILTER_INVALID_RANGE:   return "E600";
        case ErrorCode::FILTER_INVALID_RULE:    return "E601";
        case ErrorCode::NAMING_INVALID_PATTERN: return "E602";
        case ErrorCode::NAMING_INVALID_COUNT:   return "E603";
        case ErrorCode::NAMING_TIER_MISMATCH:   return "E604";

        case ErrorCode::UPDATE_FAILED:          return "E900";
        case ErrorCode::INTERNAL_ERROR:         return "E999";
    }
    return "E999";
}

std::string_view error_code_name(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::OK:                     return "OK";
        case ErrorCode::CLI_UNKNOWN_COMMAND:    return "CLI_UNKNOWN_COMMAND";
        case ErrorCode::CLI_MISSING_ARGUMENT:   return "CLI_MISSING_ARGUMENT";
        case ErrorCode::CLI_INVALID_ARGUMENT:   return "CLI_INVALID_ARGUMENT";
        case ErrorCode::CLI_INVALID_FLAG:       return "CLI_INVALID_FLAG";

        case ErrorCode::IO_FILE_NOT_FOUND:      return "IO_FILE_NOT_FOUND";
        case ErrorCode::IO_OPEN_FAILED:         return "IO_OPEN_FAILED";
        case ErrorCode::IO_READ_FAILED:         return "IO_READ_FAILED";
        case ErrorCode::IO_WRITE_FAILED:        return "IO_WRITE_FAILED";
        case ErrorCode::IO_EMPTY_FILE:          return "IO_EMPTY_FILE";
        case ErrorCode::IO_PERMISSION_DENIED:   return "IO_PERMISSION_DENIED";
        case ErrorCode::IO_IS_DIRECTORY:        return "IO_IS_DIRECTORY";
        case ErrorCode::IO_BINARY_FILE:         return "IO_BINARY_FILE";
        case ErrorCode::IO_DISK_FULL:           return "IO_DISK_FULL";

        case ErrorCode::FEN_INVALID_FORMAT:     return "FEN_INVALID_FORMAT";
        case ErrorCode::FEN_INVALID_BOARD:      return "FEN_INVALID_BOARD";
        case ErrorCode::FEN_INVALID_SIDE:       return "FEN_INVALID_SIDE";
        case ErrorCode::FEN_INVALID_CASTLING:   return "FEN_INVALID_CASTLING";
        case ErrorCode::FEN_INVALID_EP:         return "FEN_INVALID_EP";
        case ErrorCode::FEN_INVALID_COUNTERS:   return "FEN_INVALID_COUNTERS";
        case ErrorCode::FEN_ILLEGAL_POSITION:   return "FEN_ILLEGAL_POSITION";
        case ErrorCode::EPD_INVALID_SYNTAX:     return "EPD_INVALID_SYNTAX";
        case ErrorCode::EPD_INVALID_C9_WDL:     return "EPD_INVALID_C9_WDL";

        case ErrorCode::SAN_INVALID_SYNTAX:     return "SAN_INVALID_SYNTAX";
        case ErrorCode::SAN_AMBIGUOUS_MOVE:     return "SAN_AMBIGUOUS_MOVE";
        case ErrorCode::SAN_ILLEGAL_MOVE:       return "SAN_ILLEGAL_MOVE";
        case ErrorCode::SAN_NO_LEGAL_MOVE:      return "SAN_NO_LEGAL_MOVE";
        case ErrorCode::UCI_INVALID_MOVE:       return "UCI_INVALID_MOVE";

        case ErrorCode::PGN_MALFORMED_TAG:      return "PGN_MALFORMED_TAG";
        case ErrorCode::PGN_UNCLOSED_COMMENT:   return "PGN_UNCLOSED_COMMENT";
        case ErrorCode::PGN_UNCLOSED_VARIATION: return "PGN_UNCLOSED_VARIATION";
        case ErrorCode::PGN_UNEXPECTED_TOKEN:   return "PGN_UNEXPECTED_TOKEN";
        case ErrorCode::PGN_NO_GAMES_FOUND:     return "PGN_NO_GAMES_FOUND";

        case ErrorCode::FILTER_INVALID_RANGE:   return "FILTER_INVALID_RANGE";
        case ErrorCode::FILTER_INVALID_RULE:    return "FILTER_INVALID_RULE";
        case ErrorCode::NAMING_INVALID_PATTERN: return "NAMING_INVALID_PATTERN";
        case ErrorCode::NAMING_INVALID_COUNT:   return "NAMING_INVALID_COUNT";
        case ErrorCode::NAMING_TIER_MISMATCH:   return "NAMING_TIER_MISMATCH";

        case ErrorCode::UPDATE_FAILED:          return "UPDATE_FAILED";
        case ErrorCode::INTERNAL_ERROR:         return "INTERNAL_ERROR";
    }
    return "UNKNOWN_ERROR";
}

std::string_view default_hint(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::OK:
            return {};
        case ErrorCode::CLI_UNKNOWN_COMMAND:
            return "Run 'chess-books help' to see all commands.";
        case ErrorCode::CLI_MISSING_ARGUMENT:
            return "Run 'chess-books help <command>' to see required args.";
        case ErrorCode::CLI_INVALID_ARGUMENT:
            return "Check the argument value or run 'chess-books help'.";
        case ErrorCode::CLI_INVALID_FLAG:
            return "Check flag spelling with 'chess-books help <command>'.";

        case ErrorCode::IO_FILE_NOT_FOUND:
            return "Check that the file path exist.";
        case ErrorCode::IO_OPEN_FAILED:
            return "Make sure the path is a regular readable file.";
        case ErrorCode::IO_READ_FAILED:
            return "File might be truncated or unreadable.";
        case ErrorCode::IO_WRITE_FAILED:
            return "Check disk space and write permissions.";
        case ErrorCode::IO_EMPTY_FILE:
            return "Input file has no valid EPD, SAN, or PGN records.";
        case ErrorCode::IO_PERMISSION_DENIED:
            return "Check file permissions or pick a writable output dir.";
        case ErrorCode::IO_IS_DIRECTORY:
            return "Path points to a directory, expected a regular file.";
        case ErrorCode::IO_BINARY_FILE:
            return "File looks like binary/compressed data; extract it first (e.g. 7z x).";
        case ErrorCode::IO_DISK_FULL:
            return "No space left on device while writing output.";

        case ErrorCode::FEN_INVALID_FORMAT:
            return "Need at least 4 space-separated FEN fields: <board> <w|b> <castling> <ep>.";
        case ErrorCode::FEN_INVALID_BOARD:
            return "Board must have 8 slash-separated ranks totaling 8 squares each.";
        case ErrorCode::FEN_INVALID_SIDE:
            return "Side to move must be 'w' or 'b'.";
        case ErrorCode::FEN_INVALID_CASTLING:
            return "Castling rights must be '-' or subset of 'KQkq'.";
        case ErrorCode::FEN_INVALID_EP:
            return "En passant square must be '-' or valid rank-3/rank-6 square.";
        case ErrorCode::FEN_INVALID_COUNTERS:
            return "Halfmove clock must be >= 0 and fullmove number >= 1.";
        case ErrorCode::FEN_ILLEGAL_POSITION:
            return "Check both sides have one king, no pawns on rank 1/8, and opponent king isnt in check.";
        case ErrorCode::EPD_INVALID_SYNTAX:
            return "Expected '<FEN> <w|b> <castling> <ep> c9 \"<WDL>\";'.";
        case ErrorCode::EPD_INVALID_C9_WDL:
            return "Book lines must end with 'c9 \"1-0\";', 'c9 \"0-1\";', 'c9 \"1/2-1/2\";', or 'c9 \"*\";'.";

        case ErrorCode::SAN_INVALID_SYNTAX:
            return "Expected SAN like 'e4', 'Nf3', 'Bxc6+', 'e8=Q', or 'O-O'.";
        case ErrorCode::SAN_AMBIGUOUS_MOVE:
            return "Add file or rank disambiguation (e.g. 'Nbd2' or 'R1e2').";
        case ErrorCode::SAN_ILLEGAL_MOVE:
            return "Move is illegal or leaves king in check.";
        case ErrorCode::SAN_NO_LEGAL_MOVE:
            return "No legal move matches that SAN in current position.";
        case ErrorCode::UCI_INVALID_MOVE:
            return "UCI move must be 4-5 chars (like 'e2e4' or 'e7e8q') and legal.";

        case ErrorCode::PGN_MALFORMED_TAG:
            return "PGN tags should follow '[TagName \"Value\"]'.";
        case ErrorCode::PGN_UNCLOSED_COMMENT:
            return "Missing closing '}' for PGN comment.";
        case ErrorCode::PGN_UNCLOSED_VARIATION:
            return "Missing closing ')' for PGN variation.";
        case ErrorCode::PGN_UNEXPECTED_TOKEN:
            return "Check for stray punctuation in PGN movetext.";
        case ErrorCode::PGN_NO_GAMES_FOUND:
            return "No valid PGN games found in input.";

        case ErrorCode::FILTER_INVALID_RANGE:
            return "Make sure min <= max for filter bounds.";
        case ErrorCode::FILTER_INVALID_RULE:
            return "Check filter options with 'chess-books help filter'.";
        case ErrorCode::NAMING_INVALID_PATTERN:
            return "Use '[positions]-[size]-[source].epd' (or '.epd.7z' if over 400 MB).";
        case ErrorCode::NAMING_INVALID_COUNT:
            return "Position count must be a plain integer >= 1000.";
        case ErrorCode::NAMING_TIER_MISMATCH:
            return "Size must match count: small (1000-75000), medium (75001-750000), large (750001-7500000), huge (7500001+).";

        case ErrorCode::UPDATE_FAILED:
            return "Try 'chess-books update --dry-run' to see what failed.";
        case ErrorCode::INTERNAL_ERROR:
            return "Unexpected internal error; please report with the failing input.";
    }
    return {};
}

ErrorInfo make_error(ErrorCode code,
                     std::string message,
                     std::string context,
                     std::string hint,
                     std::string file_path,
                     std::uint64_t line,
                     std::uint32_t column) {
    if (hint.empty()) hint = std::string(default_hint(code));
    return ErrorInfo{code, std::move(message), std::move(context),
                     std::move(hint), std::move(file_path), line, column};
}

void set_color_enabled(bool enabled) noexcept {
    g_color_override.store(enabled ? 1 : 0, std::memory_order_relaxed);
    out_stream().set_color(enabled);
    err_stream().set_color(enabled);
}

bool is_color_enabled(bool for_stderr) noexcept {
    int ov = g_color_override.load(std::memory_order_relaxed);
    if (ov >= 0) return ov == 1;
    return detect_tty_color(for_stderr ? stderr : stdout);
}

void set_min_log_level(LogLevel level) noexcept {
    g_min_log_level.store(static_cast<std::uint8_t>(level), std::memory_order_relaxed);
}

LogLevel get_min_log_level() noexcept {
    return static_cast<LogLevel>(g_min_log_level.load(std::memory_order_relaxed));
}

Writer::Writer(std::FILE* stream, std::size_t buffer_size, bool color_enabled)
    : fd_(stream != nullptr ? CB_FILENO(stream) : -1),
      owns_fd_(false),
      write_err_(0),
      storage_(std::max<std::size_t>(buffer_size, 4096)),
      buf_(storage_.data()),
      cap_(storage_.size()),
      pos_(0),
      color_enabled_(color_enabled) {}

Writer::~Writer() {
    close();
}

Writer::Writer(Writer&& other) noexcept
    : fd_(other.fd_),
      owns_fd_(other.owns_fd_),
      write_err_(other.write_err_),
      storage_(std::move(other.storage_)),
      buf_(storage_.data()),
      cap_(storage_.size()),
      pos_(other.pos_),
      bytes_written_(other.bytes_written_),
      color_enabled_(other.color_enabled_) {
    other.fd_ = -1;
    other.owns_fd_ = false;
    other.buf_ = nullptr;
    other.cap_ = 0;
    other.pos_ = 0;
}

Writer& Writer::operator=(Writer&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        owns_fd_ = other.owns_fd_;
        write_err_ = other.write_err_;
        storage_ = std::move(other.storage_);
        buf_ = storage_.data();
        cap_ = storage_.size();
        pos_ = other.pos_;
        bytes_written_ = other.bytes_written_;
        color_enabled_ = other.color_enabled_;
        other.fd_ = -1;
        other.owns_fd_ = false;
        other.buf_ = nullptr;
        other.cap_ = 0;
        other.pos_ = 0;
    }
    return *this;
}

Result<void> Writer::open_file(std::string_view path, std::size_t buffer_size) {
    close();
    const std::string p(path);
    if (p.empty()) {
        return make_error(ErrorCode::IO_WRITE_FAILED, "Output file path is empty.");
    }
#if defined(_WIN32)
    int fd = _open(p.c_str(), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
    int fd = ::open(p.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
#endif
    if (fd < 0) {
        const int err = errno;
        if (err == EISDIR) return make_error(ErrorCode::IO_IS_DIRECTORY, "Output path '" + p + "' is a directory.", p);
        if (err == EACCES || err == EPERM) return make_error(ErrorCode::IO_PERMISSION_DENIED, "Permission denied writing '" + p + "'.", p);
        return make_error(ErrorCode::IO_WRITE_FAILED, "Could not open '" + p + "' for writing.", p);
    }
    fd_ = fd;
    owns_fd_ = true;
    write_err_ = 0;
    color_enabled_ = false;
    bytes_written_ = 0;
    pos_ = 0;
    if (storage_.size() < buffer_size) {
        storage_.resize(std::max<std::size_t>(buffer_size, 4096));
        buf_ = storage_.data();
        cap_ = storage_.size();
    }
    return Result<void>::success();
}

void Writer::close() noexcept {
    flush();
    if (owns_fd_ && fd_ >= 0) {
        CB_CLOSE(fd_);
    }
    fd_ = -1;
    owns_fd_ = false;
}

void Writer::write_fd_all(const char* data, std::size_t len) noexcept {
    if (fd_ < 0 || len == 0 || write_err_ != 0) return;
    std::size_t done = 0;
    while (done < len) {
        const auto n = CB_WRITE(fd_, data + done, len - done);
        if (n > 0) {
            done += static_cast<std::size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            write_err_ = (errno != 0) ? errno : EIO;
            break;
        }
    }
    bytes_written_ += done;
}

void Writer::append_slow(const char* data, std::size_t len) {
    flush();
    if (len >= cap_) {
        write_fd_all(data, len);
        return;
    }
    std::memcpy(buf_, data, len);
    pos_ = len;
}

void Writer::append_repeat(char c, std::size_t count) {
    while (count > 0) {
        if (pos_ == cap_) flush();
        const std::size_t chunk = std::min(count, cap_ - pos_);
        std::memset(buf_ + pos_, static_cast<unsigned char>(c), chunk);
        pos_ += chunk;
        count -= chunk;
    }
}

void Writer::append_uint(std::uint64_t value) {
    char tmp[24];
    char* p = tmp + sizeof(tmp);
    while (value >= 100) {
        const std::uint64_t rem = (value % 100) * 2;
        value /= 100;
        p -= 2;
        p[0] = DIGIT_PAIRS[rem];
        p[1] = DIGIT_PAIRS[rem + 1];
    }
    if (value >= 10) {
        const std::uint64_t idx = value * 2;
        p -= 2;
        p[0] = DIGIT_PAIRS[idx];
        p[1] = DIGIT_PAIRS[idx + 1];
    } else {
        *--p = static_cast<char>('0' + value);
    }
    append(std::string_view(p, static_cast<std::size_t>((tmp + sizeof(tmp)) - p)));
}

void Writer::append_int(std::int64_t value) {
    if (value < 0) {
        append_char('-');
        append_uint(static_cast<std::uint64_t>(-(value + 1)) + 1ULL);
    } else {
        append_uint(static_cast<std::uint64_t>(value));
    }
}

void Writer::append_double(double value, int precision) {
    if (value < 0.0) {
        append_char('-');
        value = -value;
    }
    if (precision <= 0) {
        append_uint(static_cast<std::uint64_t>(std::llround(value)));
        return;
    }
    std::uint64_t scale = 1;
    for (int i = 0; i < std::min(precision, 6); ++i) scale *= 10;
    const auto scaled = static_cast<std::uint64_t>(std::llround(value * static_cast<double>(scale)));
    append_uint(scaled / scale);
    append_char('.');
    std::uint64_t frac = scaled % scale;
    for (std::uint64_t div = scale / 10; div >= 1; div /= 10) {
        append_char(static_cast<char>('0' + (frac / div) % 10));
    }
}

void Writer::append_colored(std::string_view color, std::string_view text) {
    if (color_enabled_ && !color.empty()) {
        append(color);
        append(text);
        append(ANSI::RESET);
    } else {
        append(text);
    }
}

void Writer::flush() {
    if (pos_ > 0) {
        write_fd_all(buf_, pos_);
        pos_ = 0;
    }
}

Writer& out_stream() {
    static Writer instance(stdout, Writer::DEFAULT_BUFFER_SIZE, is_color_enabled(false));
    return instance;
}

Writer& err_stream() {
    static Writer instance(stderr, Writer::DEFAULT_BUFFER_SIZE, is_color_enabled(true));
    return instance;
}

void print_error(const ErrorInfo& err, Writer& out) {
    if (err.ok()) return;

    out.append_colored(ANSI::BOLD_RED, "ERROR");
    out.append_colored(ANSI::RED, " [");
    out.append_colored(ANSI::BOLD_RED, error_code_tag(err.code));
    out.append_colored(ANSI::RED, " ");
    out.append_colored(ANSI::RED, error_code_name(err.code));
    out.append_colored(ANSI::RED, "]: ");
    out.append_colored(ANSI::BOLD_WHITE, err.message);
    out.newline();

    if (!err.file_path.empty() || err.line > 0) {
        out.append_colored(ANSI::DIM, "  --> ");
        out.append(!err.file_path.empty() ? std::string_view(err.file_path) : std::string_view("<input>"));
        if (err.line > 0) {
            out.append_char(':');
            out.append_uint(err.line);
            if (err.column > 0) {
                out.append_char(':');
                out.append_uint(err.column);
            }
        }
        out.newline();
    }

    if (!err.context.empty()) {
        out.append_colored(ANSI::DIM, "   | ");
        out.append(err.context);
        out.newline();
    }

    const std::string_view hint = err.hint.empty() ? default_hint(err.code) : std::string_view(err.hint);
    if (!hint.empty()) {
        out.append_colored(ANSI::BOLD_BLUE, "  HELP: ");
        out.append(hint);
        out.newline();
    }
    out.flush();
}

void print_error(ErrorCode code,
                 std::string_view message,
                 std::string_view hint,
                 Writer& out) {
    print_error(make_error(code, std::string(message), {}, std::string(hint)), out);
}

void print_warning(std::string_view message, std::string_view hint, Writer& out) {
    if (static_cast<std::uint8_t>(LogLevel::WARNING) <
        static_cast<std::uint8_t>(get_min_log_level())) {
        return;
    }
    out.append_colored(ANSI::BOLD_YELLOW, "WARNING: ");
    out.append(message);
    out.newline();
    if (!hint.empty()) {
        out.append_colored(ANSI::BOLD_BLUE, "  HELP: ");
        out.append(hint);
        out.newline();
    }
    out.flush();
}

void print_info(std::string_view message, Writer& out) {
    if (static_cast<std::uint8_t>(LogLevel::INFO) <
        static_cast<std::uint8_t>(get_min_log_level())) {
        return;
    }
    out.append_colored(ANSI::GREEN, "INFO: ");
    out.append(message);
    out.newline();
    out.flush();
}

void print_success(std::string_view message, Writer& out) {
    if (static_cast<std::uint8_t>(LogLevel::SUCCESS) <
        static_cast<std::uint8_t>(get_min_log_level())) {
        return;
    }
    out.append_colored(ANSI::BOLD_GREEN, "OK: ");
    out.append(message);
    out.newline();
    out.flush();
}

void print_hint(std::string_view message, Writer& out) {
    if (static_cast<std::uint8_t>(LogLevel::HINT) <
        static_cast<std::uint8_t>(get_min_log_level())) {
        return;
    }
    out.append_colored(ANSI::BOLD_BLUE, "HINT: ");
    out.append(message);
    out.newline();
    out.flush();
}

void print_debug(std::string_view message, Writer& out) {
    if (static_cast<std::uint8_t>(LogLevel::DEBUG) <
        static_cast<std::uint8_t>(get_min_log_level())) {
        return;
    }
    out.append_colored(ANSI::BOLD_MAGENTA, "DEBUG: ");
    out.append(message);
    out.newline();
    out.flush();
}

void print_progress(std::string_view label,
                    std::uint64_t bytes_done,
                    std::uint64_t total_bytes,
                    std::uint64_t items_processed,
                    bool finished,
                    Writer& out) {
    out.append_char('\r');
    out.append_colored(ANSI::BOLD_CYAN, label);
    out.append(" [");

    constexpr std::size_t BAR_WIDTH = 24;
    double pct = 0.0;
    if (total_bytes > 0) {
        pct = std::min(100.0, (100.0 * static_cast<double>(bytes_done)) / static_cast<double>(total_bytes));
    } else if (finished) {
        pct = 100.0;
    }

    const std::size_t filled = static_cast<std::size_t>((pct / 100.0) * static_cast<double>(BAR_WIDTH));
    if (out.color_enabled()) out.append(finished ? ANSI::BOLD_GREEN : ANSI::CYAN);
    out.append_repeat('#', filled);
    if (out.color_enabled()) out.append(ANSI::DIM);
    out.append_repeat('-', BAR_WIDTH - filled);
    if (out.color_enabled()) out.append(ANSI::RESET);

    out.append("] ");
    out.append_double(pct, 1);
    out.append("%  (");
    out.append_uint(items_processed);
    out.append(" items, ");
    out.append_double(static_cast<double>(bytes_done) / (1024.0 * 1024.0), 1);
    if (total_bytes > 0) {
        out.append("/");
        out.append_double(static_cast<double>(total_bytes) / (1024.0 * 1024.0), 1);
    }
    out.append(" MiB)");

    if (finished) out.newline();
    out.flush();
}

}  // namespace chess_books