#ifndef VALIDATE_H
#define VALIDATE_H

#include "cli.h"
#include "engine/movegen.h"
#include "utils/chess_filters.h"
#include "utils/error_handling.h"
#include "utils/naming.h"

#include <cstdint>
#include <string>

namespace chess_books {

struct ValidationReport {
    std::uint64_t total_records = 0;
    std::uint64_t valid_records = 0;
    std::uint64_t error_count = 0;
    std::uint64_t duplicate_count = 0;
    std::uint64_t file_size_bytes = 0;
    bool naming_ok = true;
    bool count_matches_name = true;
    bool needs_compression = false;

    [[nodiscard]] bool passed() const noexcept {
        return error_count == 0 && duplicate_count == 0 && naming_ok && count_matches_name && !needs_compression;
    }
};

[[nodiscard]] Result<ValidationReport> validate_epd_file(std::string_view path,
                                                         std::size_t chunk_size,
                                                         int max_errors = 20,
                                                         bool strict = false,
                                                         bool quiet = false);

[[nodiscard]] Result<ValidationReport> validate_pgn_file(std::string_view path,
                                                         std::size_t chunk_size,
                                                         int max_errors = 20,
                                                         bool quiet = false);

[[nodiscard]] Result<ValidationReport> validate_san_file(std::string_view path,
                                                         std::size_t chunk_size,
                                                         int max_errors = 20,
                                                         bool quiet = false);

// Top-level command handlers wired directly into main.cpp
int run_validate_command(const ParsedCLI& cli);
int run_filter_command(const ParsedCLI& cli);
int run_info_command(const ParsedCLI& cli);
int run_rename_command(const ParsedCLI& cli);
int run_update_command(const ParsedCLI& cli);
int run_perft_command(const ParsedCLI& cli);

}  // namespace chess_books

#endif  // #ifndef VALIDATE_H