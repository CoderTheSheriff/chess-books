#include "san_to_epd.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace chess_books {

Result<SanToEpdStats> convert_san_to_epd(const SanToEpdOptions& opts) {
    if (opts.input_path.empty()) {
        return make_error(ErrorCode::CLI_MISSING_ARGUMENT, "Input SAN path is empty.");
    }
    if (!opts.final_only && (opts.min_ply < 0 || opts.max_ply < opts.min_ply)) {
        return make_error(ErrorCode::FILTER_INVALID_RANGE, "Invalid ply range for san2epd.");
    }
    if (!opts.default_wdl.empty() && !is_valid_wdl(opts.default_wdl)) {
        return make_error(ErrorCode::CLI_INVALID_ARGUMENT,
                          "Invalid default WDL '" + opts.default_wdl + "'.",
                          opts.default_wdl, "Use 1-0, 0-1, 1/2-1/2, or *.");
    }

    Board start_board;
    auto fen_res = start_board.set_fen(opts.start_fen);
    if (!fen_res) return fen_res.error();

    ChessFilter filter;
    auto cfg_res = filter.configure(opts.pos_filter);
    if (!cfg_res) return cfg_res.error();

    FileReader reader;
    auto open_res = reader.open_file(opts.input_path, opts.chunk_size_bytes);
    if (!open_res) return open_res.error();

    if (reader.total_bytes() == 0) {
        return make_error(ErrorCode::IO_EMPTY_FILE, "Input SAN file '" + opts.input_path + "' is empty.");
    }

    const bool auto_name = opts.output_path.empty();
    const std::string write_path = auto_name ? (opts.input_path + ".san2epd.tmp") : opts.output_path;

    Writer writer(nullptr, Writer::DEFAULT_BUFFER_SIZE, false);
    auto out_res = writer.open_file(write_path);
    if (!out_res) return out_res.error();

    SanParser parser(reader);
    PosSet seen(opts.deduplicate ? 65536 : 0, opts.max_dedup_entries);
    PosSet* seen_ptr = opts.deduplicate ? &seen : nullptr;

    SanLineRecord rec;
    Board board;
    StateUndo undo;
    std::vector<Board> ply_buf;
    SanToEpdStats stats;
    constexpr std::uint64_t PROGRESS_STRIDE = 10'000;

    while (true) {
        auto nxt = parser.next_line_moves(rec);
        if (!nxt) {
            ++stats.lines_failed;
            if (!opts.skip_invalid) {
                writer.close();
                if (auto_name) std::remove(write_path.c_str());
                return nxt.error();
            }
            continue;
        }
        if (!nxt.value()) break;

        ++stats.lines_read;
        if (!opts.quiet && (stats.lines_read % PROGRESS_STRIDE == 0)) {
            print_progress("san2epd", reader.bytes_read(), reader.total_bytes(), stats.positions_written);
        }

        std::string wdl = is_valid_wdl(rec.result) ? rec.result : opts.default_wdl;
        if (!is_valid_wdl(wdl)) continue;

        board = start_board;
        ply_buf.clear();
        bool line_ok = true;

        for (std::size_t i = 0; i < rec.san_moves.size(); ++i) {
            const int ply = static_cast<int>(i) + 1;

            auto m_res = parse_san(board, rec.san_moves[i]);
            if (!m_res) {
                ++stats.lines_failed;
                line_ok = false;
                if (!opts.skip_invalid) {
                    ErrorInfo err = m_res.error();
                    err.file_path = opts.input_path;
                    err.line = rec.line_number;
                    err.message += " (ply " + std::to_string(ply) + ")";
                    writer.close();
                    if (auto_name) std::remove(write_path.c_str());
                    return err;
                }
                break;
            }

            board.make_move(m_res.value(), undo);

            if (!opts.final_only && ply >= opts.min_ply && ply <= opts.max_ply) {
                ply_buf.push_back(board);
            }
        }

        if (!line_ok) continue;

        if (opts.final_only) {
            if (filter.evaluate_position(board, std::nullopt, seen_ptr) == FilterReason::ACCEPTED) {
                board.append_book_epd(writer, wdl);
                writer.newline();
                ++stats.positions_written;
            }
        } else {
            for (const Board& pos : ply_buf) {
                if (filter.evaluate_position(pos, std::nullopt, seen_ptr) == FilterReason::ACCEPTED) {
                    pos.append_book_epd(writer, wdl);
                    writer.newline();
                    ++stats.positions_written;
                }
            }
        }
    }

    writer.close();
    if (writer.has_error()) {
        if (auto_name) std::remove(write_path.c_str());
        return make_error(ErrorCode::IO_DISK_FULL, "Write error occurred while saving '" + write_path + "'.");
    }

    stats.bytes_written = writer.bytes_written();

    if (!opts.quiet) {
        print_progress("san2epd", reader.bytes_read(), reader.total_bytes(), stats.positions_written, true);
    }

    if (stats.positions_written == 0) {
        if (!opts.quiet && filter.stats().total_seen > 0) {
            filter.stats().print_summary("san2epd Filter Summary", out_stream());
        }
        if (auto_name) std::remove(write_path.c_str());
        return make_error(ErrorCode::IO_EMPTY_FILE,
                          "No positions extracted from '" + opts.input_path + "' (" +
                          std::to_string(stats.lines_read) + " lines read, " +
                          std::to_string(stats.lines_failed) + " failed).");
    }

    std::string final_path = write_path;
    if (auto_name) {
        auto name_res = format_book_filename(stats.positions_written, opts.source_tag, false);
        if (name_res) {
            final_path = name_res.value();
            if (std::rename(write_path.c_str(), final_path.c_str()) != 0) {
                print_warning("Could not rename temp file to '" + final_path + "'; kept '" + write_path + "'.");
                final_path = write_path;
            }
        } else {
            print_warning(name_res.error().message, "Output kept at '" + write_path + "'.");
        }
    }

    stats.output_path = final_path;
    return stats;
}

int run_san_to_epd(const ParsedCLI& cli) {
    if (cli.positional.empty()) {
        print_error(ErrorCode::CLI_MISSING_ARGUMENT,
                    "Missing input .san file.",
                    "Usage: chess-books convert san2epd <input.san> [output.epd] [options]");
        return 1;
    }

    SanToEpdOptions opts;
    opts.input_path = cli.positional[0];
    opts.output_path = cli.get_option("output");
    if (opts.output_path.empty() && cli.positional.size() >= 2) {
        opts.output_path = cli.positional[1];
    }
    opts.source_tag = cli.get_option("source", DEFAULT_SOURCE_TAG);
    if (cli.has_option("default-wdl")) opts.default_wdl = cli.get_option("default-wdl");
    if (cli.has_option("fen")) opts.start_fen = cli.get_option("fen");
    opts.chunk_size_bytes = cli.chunk_size_bytes;
    opts.quiet = cli.quiet;
    opts.deduplicate = !cli.has_option("no-dedup");
    opts.skip_invalid = !cli.has_option("strict");

    if (cli.has_option("ply")) {
        auto rng = parse_int_range(cli.get_option("ply"));
        if (!rng) { print_error(rng.error()); return 1; }
        opts.final_only = false;
        opts.min_ply = rng.value().first;
        opts.max_ply = rng.value().second;
    }
    if (cli.has_option("final-only")) {
        opts.final_only = true;
    }

    auto min_p = cli.get_int_option("min-pieces", opts.pos_filter.min_pieces);
    if (!min_p) { print_error(min_p.error()); return 1; }
    opts.pos_filter.min_pieces = min_p.value();

    auto max_p = cli.get_int_option("max-pieces", opts.pos_filter.max_pieces);
    if (!max_p) { print_error(max_p.error()); return 1; }
    opts.pos_filter.max_pieces = max_p.value();

    auto max_imb = cli.get_int_option("max-imbalance", opts.pos_filter.max_material_imbalance);
    if (!max_imb) { print_error(max_imb.error()); return 1; }
    opts.pos_filter.max_material_imbalance = max_imb.value();
    opts.pos_filter.exclude_in_check = cli.has_option("no-check");
    if (cli.has_option("no-terminal")) {
        opts.pos_filter.exclude_checkmate = true;
        opts.pos_filter.exclude_stalemate = true;
        opts.pos_filter.exclude_insufficient_material = true;
    }

    auto max_ram = cli.get_int_option("max-ram-entries", 0);
    if (!max_ram) { print_error(max_ram.error()); return 1; }
    opts.max_dedup_entries = static_cast<std::size_t>(std::max(0, max_ram.value()));

    auto res = convert_san_to_epd(opts);
    if (!res) {
        print_error(res.error());
        return 1;
    }

    const SanToEpdStats& st = res.value();
    if (st.lines_failed > 0) {
        print_warning("Skipped " + std::to_string(st.lines_failed) + " SAN lines with illegal moves.");
    }
    if (st.positions_written < MIN_BOOK_POSITIONS) {
        print_warning("Book has only " + std::to_string(st.positions_written) + " positions (repo minimum is 1000).");
    }
    if (needs_7z_compression(st.bytes_written)) {
        print_warning("Output exceeds 400 MB (" + std::to_string(st.bytes_written / (1024 * 1024)) + " MiB).",
                      "Compress to '.epd.7z' before opening a PR.");
    }

    print_success("Converted " + std::to_string(st.lines_read) + " SAN lines -> " +
                  std::to_string(st.positions_written) + " unique EPD positions in '" +
                  st.output_path + "'.");
    return 0;
}

}  // namespace chess_books