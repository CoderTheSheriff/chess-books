#ifndef PGN_TO_EPD_H
#define PGN_TO_EPD_H

#include "../engine/movegen.h"
#include "../utils/chess_filters.h"
#include "../cli.h"
#include "../utils/error_handling.h"
#include "../utils/naming.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace chess_books {

struct PgnToEpdOptions {
    std::string input_path;
    std::string output_path;  // empty = auto-name via naming.h
    std::string source_tag = std::string(DEFAULT_SOURCE_TAG);
    std::string default_wdl = "*";  // fallback when Result is missing

    bool final_only = true;  // default: emit final position of each game; --ply enables window mode
    int min_ply = 8;
    int max_ply = 16;
    int max_positions_per_game = 0;

    std::size_t chunk_size_bytes = FileReader::DEFAULT_CHUNK_SIZE;
    std::size_t max_dedup_entries = 0;
    bool deduplicate = true;
    bool skip_invalid = true;
    bool quiet = false;
    bool verbose = false;

    PositionFilterConfig pos_filter{};
    GameFilterConfig game_filter{};
};

struct PgnToEpdStats {
    std::uint64_t games_read = 0;
    std::uint64_t games_accepted = 0;
    std::uint64_t games_failed = 0;
    std::uint64_t positions_written = 0;
    std::uint64_t bytes_written = 0;
    std::string output_path;
};

[[nodiscard]] Result<PgnToEpdStats> convert_pgn_to_epd(const PgnToEpdOptions& opts);
int run_pgn_to_epd(const ParsedCLI& cli);

}  // namespace chess_books

#endif  // #ifndef PGN_TO_EPD_H