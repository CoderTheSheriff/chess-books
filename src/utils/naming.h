#ifndef NAMING_H
#define NAMING_H

#include "error_handling.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace chess_books {

inline constexpr std::uint64_t MIN_BOOK_POSITIONS          = 1'000;
inline constexpr std::uint64_t COMPRESSION_THRESHOLD_BYTES = 400ULL * 1024 * 1024;  // over 400 MB needs .epd.7z
inline constexpr std::string_view DEFAULT_SOURCE_TAG       = "unk";

// small: 1000-75000, medium: 75001-750000, large: 750001-7500000, huge: 7500001+
enum class BookSizeTier : std::uint8_t {
    SMALL = 0,
    MEDIUM,
    LARGE,
    HUGE
};

enum class BookFileFormat : std::uint8_t {
    UNKNOWN = 0,
    EPD,
    EPD_7Z,
    PGN,
    SAN,
    FEN
};

struct BookNameInfo {
    std::uint64_t count = 0;
    BookSizeTier tier = BookSizeTier::SMALL;
    std::string tier_label;
    std::string source;
    std::string extension;
    bool compressed = false;
};

[[nodiscard]] Result<BookSizeTier> classify_size_tier(std::uint64_t count);
[[nodiscard]] std::string_view size_tier_to_string(BookSizeTier tier) noexcept;
[[nodiscard]] Result<BookSizeTier> parse_size_tier(std::string_view text);
[[nodiscard]] bool needs_7z_compression(std::uint64_t file_size_bytes) noexcept;

[[nodiscard]] std::string sanitize_source(std::string_view raw);

[[nodiscard]] Result<std::string> format_book_filename(std::uint64_t count,
                                                       std::string_view source = DEFAULT_SOURCE_TAG,
                                                       bool compressed = false);

[[nodiscard]] Result<BookNameInfo> parse_book_filename(std::string_view path_or_name);

[[nodiscard]] std::string extract_basename(std::string_view path);
[[nodiscard]] std::string extract_extension(std::string_view path);
[[nodiscard]] BookFileFormat detect_format_from_path(std::string_view path) noexcept;
[[nodiscard]] bool is_supported_extension(std::string_view ext) noexcept;

}  // namespace chess_books

#endif  // #ifndef NAMING_H