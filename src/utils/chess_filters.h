#ifndef CHESS_FILTERS_H
#define CHESS_FILTERS_H

#include "../engine/movegen.h"
#include "error_handling.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_books {

enum class SideFilter : std::uint8_t {
    ANY = 0,
    WHITE_ONLY,
    BLACK_ONLY
};

enum ResultMask : std::uint8_t {
    RESULT_NONE      = 0,
    RESULT_WHITE_WIN = 1 << 0,
    RESULT_BLACK_WIN = 1 << 1,
    RESULT_DRAW      = 1 << 2,
    RESULT_UNKNOWN   = 1 << 3,
    RESULT_ALL       = 0x0F
};

enum class FilterReason : std::uint8_t {
    ACCEPTED = 0,
    REJECTED_ILLEGAL,
    REJECTED_INVALID_WDL,
    REJECTED_PIECE_COUNT,
    REJECTED_MATERIAL_IMBALANCE,
    REJECTED_FULLMOVE_RANGE,
    REJECTED_SIDE_TO_MOVE,
    REJECTED_IN_CHECK,
    REJECTED_CHECKMATE,
    REJECTED_STALEMATE,
    REJECTED_INSUFFICIENT_MATERIAL,
    REJECTED_FIFTY_MOVE_DRAW,
    REJECTED_MIN_LEGAL_MOVES,
    REJECTED_EVAL_RANGE,
    REJECTED_DUPLICATE,
    REJECTED_ELO,
    REJECTED_RESULT,
    REJECTED_GAME_LENGTH,
    REJECTED_YEAR,
    REJECTED_TAG_MISMATCH,
    REJECTED_TERMINATION
};

[[nodiscard]] std::string_view filter_reason_to_string(FilterReason reason) noexcept;

struct PositionFilterConfig {
    int min_pieces = 2;
    int max_pieces = 32;
    int max_material_imbalance = 100;

    int min_fullmove = 1;
    int max_fullmove = 65535;
    SideFilter side_filter = SideFilter::ANY;

    bool exclude_in_check = false;
    bool exclude_checkmate = false;
    bool exclude_stalemate = false;
    bool exclude_insufficient_material = false;
    bool exclude_fifty_move_draw = false;
    int min_legal_moves = 0;

    bool require_valid_c9_wdl = false;
    std::uint8_t allowed_wdl = RESULT_ALL;

    bool enable_eval_filter = false;
    int min_eval_cp = -10000;
    int max_eval_cp = 10000;
    bool require_eval_present = false;

    [[nodiscard]] Result<void> validate() const;
    [[nodiscard]] static PositionFilterConfig book_epd_preset();
};

struct GameFilterConfig {
    int min_elo = 0;
    int max_elo = 9999;
    int min_avg_elo = 0;
    int max_elo_diff = 9999;
    bool require_both_elos = false;

    std::size_t min_plies = 0;
    std::size_t max_plies = 10000;

    std::uint8_t allowed_results = RESULT_ALL;

    int min_year = 0;
    int max_year = 9999;

    std::string eco_prefix;
    std::string event_contains;
    std::string white_contains;
    std::string black_contains;
    bool exclude_time_forfeit = false;

    [[nodiscard]] Result<void> validate() const;
    [[nodiscard]] static GameFilterConfig high_elo_preset(int min_elo = 2600);
};

// flat open-addressing hash set for zobrist hashes
class PosSet {
public:
    explicit PosSet(std::size_t reserve_count = 65536, std::size_t max_entries = 0);

    [[nodiscard]] bool insert_if_unique(std::uint64_t hash);
    [[nodiscard]] bool contains(std::uint64_t hash) const noexcept;
    [[nodiscard]] std::size_t size() const noexcept { return count_; }
    [[nodiscard]] bool capacity_reached() const noexcept { return capped_; }
    void clear();

private:
    void rehash(std::size_t new_cap);

    std::vector<std::uint64_t> table_;
    std::size_t mask_ = 0;
    std::size_t count_ = 0;
    std::size_t max_entries_ = 0;
    bool has_zero_ = false;
    bool capped_ = false;
};

struct FilterStats {
    std::uint64_t total_seen = 0;
    std::uint64_t total_accepted = 0;
    std::uint64_t rejected_illegal = 0;
    std::uint64_t rejected_wdl = 0;
    std::uint64_t rejected_piece_count = 0;
    std::uint64_t rejected_material = 0;
    std::uint64_t rejected_fullmove = 0;
    std::uint64_t rejected_side = 0;
    std::uint64_t rejected_check = 0;
    std::uint64_t rejected_terminal = 0;
    std::uint64_t rejected_eval = 0;
    std::uint64_t rejected_duplicate = 0;
    std::uint64_t rejected_elo = 0;
    std::uint64_t rejected_result = 0;
    std::uint64_t rejected_length = 0;
    std::uint64_t rejected_tag = 0;

    void record(FilterReason reason) noexcept;
    void reset() noexcept;
    void print_summary(std::string_view title = "Filter Summary",
                       Writer& out = out_stream()) const;
};

class ChessFilter {
public:
    ChessFilter() = default;
    explicit ChessFilter(PositionFilterConfig pos_cfg, GameFilterConfig game_cfg = {});

    [[nodiscard]] Result<void> configure(PositionFilterConfig pos_cfg, GameFilterConfig game_cfg = {});

    [[nodiscard]] FilterReason evaluate_position(const Board& board,
                                                 std::optional<int> eval_cp = std::nullopt,
                                                 PosSet* seen = nullptr);

    [[nodiscard]] FilterReason evaluate_epd_view(const EpdView& view,
                                                 std::string_view effective_wdl,
                                                 Board& scratch_board,
                                                 PosSet* seen = nullptr,
                                                 bool sanitize_board = false);

    [[nodiscard]] FilterReason evaluate_epd(const EpdRecord& rec,
                                            Board& scratch_board,
                                            PosSet* seen = nullptr);

    [[nodiscard]] FilterReason evaluate_game(const PgnGame& game);

    [[nodiscard]] const PositionFilterConfig& position_config() const noexcept { return pos_cfg_; }
    [[nodiscard]] const GameFilterConfig& game_config() const noexcept { return game_cfg_; }
    [[nodiscard]] const FilterStats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_.reset(); }

private:
    PositionFilterConfig pos_cfg_{};
    GameFilterConfig game_cfg_{};
    FilterStats stats_{};
};

[[nodiscard]] Result<std::pair<int, int>> parse_int_range(std::string_view spec);

}  // namespace chess_books

#endif  // #ifndef CHESS_FILTERS_H