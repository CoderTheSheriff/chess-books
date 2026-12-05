#include "naming.h"

#include <cctype>
#include <charconv>

namespace chess_books {

namespace {

std::string to_lower_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char c : sv) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

}  // namespace

Result<BookSizeTier> classify_size_tier(std::uint64_t count) {
    if (count < MIN_BOOK_POSITIONS) {
        return make_error(
            ErrorCode::NAMING_INVALID_COUNT,
            "Book has " + std::to_string(count) + " positions, minimum required is 1000.",
            "count=" + std::to_string(count)
        );
    }
    if (count <= 75'000)    return BookSizeTier::SMALL;
    if (count <= 750'000)   return BookSizeTier::MEDIUM;
    if (count <= 7'500'000) return BookSizeTier::LARGE;
    return BookSizeTier::HUGE;
}

std::string_view size_tier_to_string(BookSizeTier tier) noexcept {
    switch (tier) {
        case BookSizeTier::SMALL:  return "small";
        case BookSizeTier::MEDIUM: return "medium";
        case BookSizeTier::LARGE:  return "large";
        case BookSizeTier::HUGE:   return "huge";
    }
    return "small";
}

Result<BookSizeTier> parse_size_tier(std::string_view text) {
    const std::string lower = to_lower_ascii(text);
    if (lower == "small")  return BookSizeTier::SMALL;
    if (lower == "medium") return BookSizeTier::MEDIUM;
    if (lower == "large")  return BookSizeTier::LARGE;
    if (lower == "huge")   return BookSizeTier::HUGE;

    return make_error(
        ErrorCode::NAMING_INVALID_PATTERN,
        "Unknown book size category: '" + std::string(text) + "'",
        std::string(text),
        "Valid sizes: small (1000-75000), medium (75001-750000), large (750001-7500000), huge (7500001+)."
    );
}

bool needs_7z_compression(std::uint64_t file_size_bytes) noexcept {
    return file_size_bytes > COMPRESSION_THRESHOLD_BYTES;
}

std::string sanitize_source(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    bool last_hyphen = false;

    for (unsigned char c : raw) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::tolower(c)));
            last_hyphen = false;
        } else if (c == '-' || c == '_' || c == ' ') {
            if (!out.empty() && !last_hyphen) {
                out.push_back('-');
                last_hyphen = true;
            }
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? std::string(DEFAULT_SOURCE_TAG) : out;
}

std::string extract_basename(std::string_view path) {
    const std::size_t pos = path.find_last_of("/\\");
    return pos == std::string_view::npos ? std::string(path) : std::string(path.substr(pos + 1));
}

std::string extract_extension(std::string_view path) {
    const std::string base = extract_basename(path);
    const std::string lower = to_lower_ascii(base);
    if (lower.size() > 7 && lower.ends_with(".epd.7z")) return "epd.7z";
    const std::size_t dot = lower.find_last_of('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= lower.size()) return {};
    return lower.substr(dot + 1);
}

BookFileFormat detect_format_from_path(std::string_view path) noexcept {
    const std::string ext = extract_extension(path);
    if (ext == "epd")    return BookFileFormat::EPD;
    if (ext == "epd.7z") return BookFileFormat::EPD_7Z;
    if (ext == "pgn")    return BookFileFormat::PGN;
    if (ext == "san")    return BookFileFormat::SAN;
    if (ext == "fen")    return BookFileFormat::FEN;
    return BookFileFormat::UNKNOWN;
}

bool is_supported_extension(std::string_view ext) noexcept {
    const std::string lower = to_lower_ascii(ext);
    return lower == "epd" || lower == "epd.7z" || lower == "pgn" || lower == "san" || lower == "fen";
}

Result<std::string> format_book_filename(std::uint64_t count,
                                         std::string_view source,
                                         bool compressed) {
    auto tier_res = classify_size_tier(count);
    if (!tier_res) return tier_res.error();

    const std::string clean_source = sanitize_source(source);
    const std::string_view tier_str = size_tier_to_string(tier_res.value());
    const std::string_view ext = compressed ? ".epd.7z" : ".epd";

    std::string result;
    result.reserve(32 + clean_source.size() + ext.size());
    result += std::to_string(count);
    result.push_back('-');
    result += tier_str;
    result.push_back('-');
    result += clean_source;
    result += ext;
    return result;
}

Result<BookNameInfo> parse_book_filename(std::string_view path_or_name) {
    const std::string base = extract_basename(path_or_name);
    const std::string lower_base = to_lower_ascii(base);

    bool compressed = false;
    std::string ext;
    std::size_t stem_len = 0;

    if (lower_base.size() > 7 && lower_base.ends_with(".epd.7z")) {
        compressed = true;
        ext = "epd.7z";
        stem_len = base.size() - 7;
    } else if (lower_base.size() > 4 && lower_base.ends_with(".epd")) {
        compressed = false;
        ext = "epd";
        stem_len = base.size() - 4;
    } else {
        return make_error(ErrorCode::NAMING_INVALID_PATTERN, "Book file must end with '.epd' or '.epd.7z'.", base);
    }

    const std::string_view stem(base.data(), stem_len);
    const std::size_t first_dash = stem.find('-');
    if (first_dash == std::string_view::npos || first_dash == 0) {
        return make_error(ErrorCode::NAMING_INVALID_PATTERN, "Book filename does not match '[positions]-[size]-[source].epd'.", base);
    }

    const std::size_t second_dash = stem.find('-', first_dash + 1);
    if (second_dash == std::string_view::npos || second_dash + 1 >= stem.size()) {
        return make_error(ErrorCode::NAMING_INVALID_PATTERN, "Book filename is missing '[size]-[source]' parts.", base);
    }

    const std::string_view count_sv = stem.substr(0, first_dash);
    const std::string_view tier_sv = stem.substr(first_dash + 1, second_dash - first_dash - 1);
    const std::string_view source_sv = stem.substr(second_dash + 1);

    if (count_sv.front() == '0') {
        return make_error(ErrorCode::NAMING_INVALID_COUNT, "Position count cannot have leading zeros.", base);
    }
    std::uint64_t count = 0;
    auto [ptr, ec] = std::from_chars(count_sv.data(), count_sv.data() + count_sv.size(), count);
    if (ec != std::errc() || ptr != count_sv.data() + count_sv.size()) {
        return make_error(ErrorCode::NAMING_INVALID_COUNT, "Invalid position count '" + std::string(count_sv) + "'.", base);
    }

    auto expected_tier_res = classify_size_tier(count);
    if (!expected_tier_res) {
        ErrorInfo err = expected_tier_res.error();
        err.context = base;
        return err;
    }

    auto parsed_tier_res = parse_size_tier(tier_sv);
    if (!parsed_tier_res) return parsed_tier_res.error();

    if (parsed_tier_res.value() != expected_tier_res.value()) {
        const std::string expected_str(size_tier_to_string(expected_tier_res.value()));
        return make_error(
            ErrorCode::NAMING_TIER_MISMATCH,
            "Size '" + std::string(tier_sv) + "' does not match count " + std::to_string(count) +
            " (should be '" + expected_str + "').",
            base
        );
    }

    for (unsigned char c : source_sv) {
        if (!(std::islower(c) || std::isdigit(c) || c == '-')) {
            return make_error(
                ErrorCode::NAMING_INVALID_PATTERN,
                "Source tag '" + std::string(source_sv) + "' must be lowercase.",
                base,
                "Use short lowercase tags like 'selfgen', 'lichess', 'twic', or 'unk'."
            );
        }
    }

    BookNameInfo info;
    info.count = count;
    info.tier = parsed_tier_res.value();
    info.tier_label = std::string(size_tier_to_string(info.tier));
    info.source = std::string(source_sv);
    info.extension = std::move(ext);
    info.compressed = compressed;
    return info;
}

}  // namespace chess_books