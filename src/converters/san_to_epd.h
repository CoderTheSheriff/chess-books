#ifndef SAN_TO_EPD_H
#define SAN_TO_EPD_H

#include "../engine/movegen.h"
#include "../utils/chess_filters.h"
#include "../cli.h"
#include "../utils/error_handling.h"
#include "../utils/naming.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace chess_books {

struct SanToEpdOptions {
    std::string input_path;
    std::string output_path;  // empty = auto-name via naming.h
    std::string source_tag = std::string(DEFAULT_SOURCE_TAG);
    std::string default_wdl = "*";
    std::string start_fen = std::string(Board::STARTPOS_FEN);

    bool final_only = true;
    int min_ply = 8;
    int max_ply = 16;

    std::size_t chunk_size_bytes = FileReader::DEFAULT_CHUNK_SIZE;
    std::size_t max_dedup_entries = 0;
    bool deduplicate = true;
    bool skip_invalid = true;
    bool quiet = false;

    PositionFilterConfig pos_filter{};
};

struct SanToEpdStats {
    std::uint64_t lines_read = 0;
    std::uint64_t lines_failed = 0;
    std::uint64_t positions_written = 0;
    std::uint64_t bytes_written = 0;
    std::string output_path;
};

[[nodiscard]] Result<SanToEpdStats> convert_san_to_epd(const SanToEpdOptions& opts);
int run_san_to_epd(const ParsedCLI& cli);

}  // namespace chess_books

#endif  // #ifndef SAN_TO_EPD_H