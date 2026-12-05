#include "../engine/movegen.h"
#include "../utils/chess_filters.h"
#include "../cli.h"
#include "../utils/error_handling.h"
#include "../utils/naming.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>

namespace chess_books {

int run_epd_cleaner(const ParsedCLI& cli) {
    if (cli.positional.empty()) {
        print_error(ErrorCode::CLI_MISSING_ARGUMENT,
                    "Missing input .epd file for 'clean'.",
                    "Usage: chess-books clean <input.epd> [output.epd] [options]");
        return 1;
    }

    const std::string input_path = cli.positional[0];
    std::string output_path = cli.get_option("output");
    if (output_path.empty() && cli.positional.size() >= 2) {
        output_path = cli.positional[1];
    }

    const bool auto_name = output_path.empty();
    const std::string source_tag = cli.get_option("source", DEFAULT_SOURCE_TAG);
    const bool require_wdl = cli.has_option("require-wdl");
    const std::string default_wdl = cli.has_option("default-wdl")
        ? cli.get_option("default-wdl")
        : (require_wdl ? std::string{} : std::string("*"));
    const bool strict = cli.has_option("strict");

    if (!default_wdl.empty() && !is_valid_wdl(default_wdl)) {
        print_error(ErrorCode::CLI_INVALID_ARGUMENT,
                    "Invalid --default-wdl '" + default_wdl + "'.",
                    "Use one of: 1-0, 0-1, 1/2-1/2, *.");
        return 1;
    }

    PositionFilterConfig cfg;
    cfg.require_valid_c9_wdl = true;
    cfg.exclude_in_check = cli.has_option("no-check");
    if (cli.has_option("no-terminal")) {
        cfg.exclude_checkmate = true;
        cfg.exclude_stalemate = true;
        cfg.exclude_insufficient_material = true;
    }

    auto min_p = cli.get_int_option("min-pieces", cfg.min_pieces);
    if (!min_p) { print_error(min_p.error()); return 1; }
    cfg.min_pieces = min_p.value();

    auto max_p = cli.get_int_option("max-pieces", cfg.max_pieces);
    if (!max_p) { print_error(max_p.error()); return 1; }
    cfg.max_pieces = max_p.value();

    auto max_imb = cli.get_int_option("max-imbalance", cfg.max_material_imbalance);
    if (!max_imb) { print_error(max_imb.error()); return 1; }
    cfg.max_material_imbalance = max_imb.value();

    if (cli.has_option("eval")) {
        auto rng = parse_int_range(cli.get_option("eval"));
        if (!rng) { print_error(rng.error()); return 1; }
        cfg.enable_eval_filter = true;
        cfg.min_eval_cp = rng.value().first;
        cfg.max_eval_cp = rng.value().second;
    }

    auto max_ram_res = cli.get_int_option("max-ram-entries", 0);
    if (!max_ram_res) { print_error(max_ram_res.error()); return 1; }

    ChessFilter filter;
    auto cfg_res = filter.configure(cfg);
    if (!cfg_res) { print_error(cfg_res.error()); return 1; }

    FileReader reader;
    auto open_res = reader.open_file(input_path, cli.chunk_size_bytes);
    if (!open_res) { print_error(open_res.error()); return 1; }

    if (reader.total_bytes() == 0) {
        print_error(ErrorCode::IO_EMPTY_FILE, "Input file '" + input_path + "' is empty.");
        return 1;
    }

    const std::string write_path = auto_name ? (input_path + ".clean.tmp") : output_path;
    Writer writer(nullptr, Writer::DEFAULT_BUFFER_SIZE, false);
    auto out_res = writer.open_file(write_path);
    if (!out_res) { print_error(out_res.error()); return 1; }

    EpdParser parser(reader);
    PosSet seen(65536, static_cast<std::size_t>(std::max(0, max_ram_res.value())));
    Board scratch;
    EpdView view;

    std::uint64_t written = 0;
    std::uint64_t parse_errors = 0;
    std::uint64_t filled_wdl = 0;
    constexpr std::uint64_t PROGRESS_STRIDE = 50'000;
    const auto t0 = std::chrono::steady_clock::now();

    while (true) {
        auto nxt = parser.next_view(view);
        if (!nxt) {
            ++parse_errors;
            if (strict) {
                print_error(nxt.error());
                writer.close();
                if (auto_name) std::remove(write_path.c_str());
                return 1;
            }
            if (cli.verbose) print_debug("Skipped line " + std::to_string(nxt.error().line) + ": " + nxt.error().message);
            continue;
        }
        if (!nxt.value()) break;

        // fill missing c9 wdl (e.g. UHO or raw fen) unless --require-wdl was passed
        std::string_view eff_wdl = view.wdl;
        if (!is_valid_wdl(eff_wdl)) {
            if (!default_wdl.empty()) {
                eff_wdl = default_wdl;
                ++filled_wdl;
            }
        }

        // validate fen strictly before converting and sanitize stale castling/ep
        const FilterReason reason = filter.evaluate_epd_view(view, eff_wdl, scratch, &seen, true);
        if (reason == FilterReason::ACCEPTED) {
            scratch.append_book_epd(writer, eff_wdl);
            writer.newline();
            ++written;
        } else if (strict && reason == FilterReason::REJECTED_ILLEGAL) {
            print_error(make_error(ErrorCode::FEN_ILLEGAL_POSITION,
                                   "Illegal FEN position while cleaning.",
                                   std::string(view.fen4), {}, input_path, view.line_number));
            writer.close();
            if (auto_name) std::remove(write_path.c_str());
            return 1;
        }

        if (!cli.quiet && (filter.stats().total_seen % PROGRESS_STRIDE == 0)) {
            print_progress("Cleaning", reader.bytes_read(), reader.total_bytes(), filter.stats().total_seen);
        }
    }

    writer.close();
    if (writer.has_error()) {
        print_error(ErrorCode::IO_DISK_FULL, "Write error occurred while saving '" + write_path + "'.");
        if (auto_name) std::remove(write_path.c_str());
        return 1;
    }

    const std::uint64_t out_bytes = writer.bytes_written();
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    if (!cli.quiet) {
        print_progress("Cleaning", reader.bytes_read(), reader.total_bytes(), filter.stats().total_seen, true);
        filter.stats().print_summary("EPD Cleaner Summary", out_stream());
        if (secs > 0.0 && filter.stats().total_seen > 0) {
            const std::uint64_t rate = static_cast<std::uint64_t>(static_cast<double>(filter.stats().total_seen) / secs);
            print_info("Speed: " + std::to_string(rate) + " pos/s (" + std::to_string(static_cast<int>(secs * 1000.0)) + " ms)");
        }
    }

    if (parse_errors > 0) {
        print_warning("Skipped " + std::to_string(parse_errors) + " malformed EPD lines.");
    }
    if (filled_wdl > 0) {
        print_warning("Added default c9 \"" + default_wdl + "\"; to " + std::to_string(filled_wdl) +
                      " lines missing c9.");
    }
    if (seen.capacity_reached()) {
        print_warning("Dedup table hit --max-ram-entries cap; some later duplicates may remain.");
    }
    if (written == 0) {
        print_error(ErrorCode::IO_EMPTY_FILE, "No valid EPD positions remained after cleaning.");
        if (auto_name) std::remove(write_path.c_str());
        return 1;
    }

    std::string final_path = write_path;
    if (auto_name) {
        auto name_res = format_book_filename(written, source_tag, false);
        if (name_res) {
            final_path = name_res.value();
            if (std::rename(write_path.c_str(), final_path.c_str()) != 0) {
                print_warning("Could not rename temp file to '" + final_path + "'; kept '" + write_path + "'.");
                final_path = write_path;
            }
        } else {
            print_warning(name_res.error().message, "Output kept at '" + write_path + "'.");
        }
    } else if (written < MIN_BOOK_POSITIONS) {
        print_warning("Book has only " + std::to_string(written) + " positions (repo minimum is 1000).");
    }

    if (needs_7z_compression(out_bytes)) {
        print_warning("Output exceeds 400 MB (" + std::to_string(out_bytes / (1024 * 1024)) + " MiB).",
                      "Compress it to '.epd.7z' before opening a PR (e.g. 7z a " + final_path + ".7z " + final_path + ").");
    }

    print_success("Wrote " + std::to_string(written) + " unique book positions to '" + final_path + "'.");
    return 0;
}

}  // namespace chess_books

#ifdef EPD_CLEANER_STANDALONE
int main(int argc, char** argv) {
    using namespace chess_books;

    std::vector<const char*> forwarded;
    forwarded.reserve(static_cast<std::size_t>(argc) + 1);
    forwarded.push_back(argv[0]);

    int first_non_flag = 1;
    while (first_non_flag < argc) {
        std::string_view a(argv[first_non_flag]);
        if (a == "--no-color" || a == "--color" || a == "--quiet" || a == "-q" || a == "--verbose") {
            forwarded.push_back(argv[first_non_flag++]);
        } else {
            break;
        }
    }
    if (first_non_flag < argc) {
        const Command first = parse_command_name(argv[first_non_flag]);
        if (first != Command::CLEAN && first != Command::HELP && first != Command::VERSION && first != Command::GUIDE) {
            forwarded.push_back("clean");
        }
    } else {
        forwarded.push_back("help");
        forwarded.push_back("clean");
    }
    for (int i = first_non_flag; i < argc; ++i) forwarded.push_back(argv[i]);

    auto cli_res = parse_cli(static_cast<int>(forwarded.size()), forwarded.data());
    if (!cli_res) {
        print_error(cli_res.error());
        return 1;
    }

    const ParsedCLI& cli = cli_res.value();
    apply_cli_globals(cli);

    if (cli.command == Command::HELP)    { print_help(cli.subcommand); return 0; }
    if (cli.command == Command::GUIDE)   { print_guide(); return 0; }
    if (cli.command == Command::VERSION) { print_version(); return 0; }
    return run_epd_cleaner(cli);
}
#endif