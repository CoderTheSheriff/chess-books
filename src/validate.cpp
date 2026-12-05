#include "validate.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <filesystem>

namespace chess_books {

namespace fs = std::filesystem;

Result<ValidationReport> validate_epd_file(std::string_view path,
                                           std::size_t chunk_size,
                                           int max_errors,
                                           bool strict,
                                           bool quiet) {
    FileReader reader;
    auto open_res = reader.open_file(path, chunk_size);
    if (!open_res) return open_res.error();

    if (reader.total_bytes() == 0) {
        return make_error(ErrorCode::IO_EMPTY_FILE, "File '" + std::string(path) + "' is empty.", std::string(path));
    }

    ValidationReport rep;
    rep.file_size_bytes = reader.total_bytes();
    rep.needs_compression = needs_7z_compression(rep.file_size_bytes);

    auto name_res = parse_book_filename(path);
    if (!name_res) {
        rep.naming_ok = false;
        if (strict) {
            print_error(name_res.error());
            ++rep.error_count;
        } else {
            print_warning("Filename does not follow repo naming: " + name_res.error().message, name_res.error().hint);
        }
    }

    if (rep.needs_compression) {
        print_warning("File exceeds 400 MB (" + std::to_string(rep.file_size_bytes / (1024 * 1024)) + " MiB).",
                      "Compress to '.epd.7z' using LZMA2 before opening a PR.");
    }

    EpdParser parser(reader);
    PosSet seen(65536);
    Board board;
    EpdView view;
    constexpr std::uint64_t PROGRESS_STRIDE = 50'000;
    const auto t0 = std::chrono::steady_clock::now();

    while (true) {
        auto nxt = parser.next_book_view(view);
        if (!nxt) {
            ++rep.total_records;
            ++rep.error_count;
            print_error(nxt.error());
            if (max_errors > 0 && static_cast<int>(rep.error_count) >= max_errors) break;
            continue;
        }
        if (!nxt.value()) break;

        ++rep.total_records;
        auto fen_res = board.set_fen(view.fen4);
        if (!fen_res) {
            ++rep.error_count;
            ErrorInfo err = fen_res.error();
            err.file_path = std::string(path);
            err.line = view.line_number;
            print_error(err);
            if (max_errors > 0 && static_cast<int>(rep.error_count) >= max_errors) break;
            continue;
        }

        if (!seen.insert_if_unique(board.hash())) {
            ++rep.duplicate_count;
            if (strict && (max_errors <= 0 || static_cast<int>(rep.error_count + rep.duplicate_count) <= max_errors)) {
                print_error(make_error(ErrorCode::EPD_INVALID_SYNTAX, "Duplicate position found in EPD book.",
                                       std::string(view.fen4), "Run 'chess-books clean' to deduplicate.", std::string(path), view.line_number));
            }
            continue;
        }

        ++rep.valid_records;
        if (!quiet && (rep.total_records % PROGRESS_STRIDE == 0)) {
            print_progress("Validating", reader.bytes_read(), reader.total_bytes(), rep.total_records);
        }
    }

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!quiet) {
        print_progress("Validating", reader.bytes_read(), reader.total_bytes(), rep.total_records, true);
        if (secs > 0.0 && rep.total_records > 0) {
            const std::uint64_t rate = static_cast<std::uint64_t>(static_cast<double>(rep.total_records) / secs);
            print_info("Validated at " + std::to_string(rate) + " pos/s (" + std::to_string(static_cast<int>(secs * 1000.0)) + " ms)");
        }
    }

    if (name_res && name_res.value().count != rep.valid_records) {
        rep.count_matches_name = false;
        print_error(ErrorCode::NAMING_INVALID_COUNT,
                    "Filename says " + std::to_string(name_res.value().count) + " positions, but file has " +
                    std::to_string(rep.valid_records) + " unique valid positions.",
                    "Run 'chess-books rename " + std::string(path) + " --source " + name_res.value().source + "'.");
    }

    if (rep.valid_records < MIN_BOOK_POSITIONS) {
        print_warning("Book has only " + std::to_string(rep.valid_records) + " unique positions (minimum is 1000).");
    }

    return rep;
}

Result<ValidationReport> validate_pgn_file(std::string_view path,
                                           std::size_t chunk_size,
                                           int max_errors,
                                           bool quiet) {
    FileReader reader;
    auto open_res = reader.open_file(path, chunk_size);
    if (!open_res) return open_res.error();

    if (reader.total_bytes() == 0) {
        return make_error(ErrorCode::IO_EMPTY_FILE, "File '" + std::string(path) + "' is empty.", std::string(path));
    }

    ValidationReport rep;
    rep.file_size_bytes = reader.total_bytes();
    PgnParser parser(reader);
    PgnGame game;
    Board board;

    while (true) {
        auto nxt = parser.next_game(game);
        if (!nxt) {
            ++rep.total_records;
            ++rep.error_count;
            print_error(nxt.error());
            if (max_errors > 0 && static_cast<int>(rep.error_count) >= max_errors) break;
            continue;
        }
        if (!nxt.value()) break;

        ++rep.total_records;
        auto replay = PgnParser::replay_game(game, board, path);
        if (!replay) {
            ++rep.error_count;
            ErrorInfo err = replay.error();
            err.message = "Game #" + std::to_string(rep.total_records) + ": " + err.message;
            print_error(err);
            if (max_errors > 0 && static_cast<int>(rep.error_count) >= max_errors) break;
            continue;
        }
        ++rep.valid_records;

        if (!quiet && (rep.total_records % 2000 == 0)) {
            print_progress("Validating PGN", reader.bytes_read(), reader.total_bytes(), rep.total_records);
        }
    }

    if (!quiet) {
        print_progress("Validating PGN", reader.bytes_read(), reader.total_bytes(), rep.total_records, true);
    }
    return rep;
}

Result<ValidationReport> validate_san_file(std::string_view path,
                                           std::size_t chunk_size,
                                           int max_errors,
                                           bool quiet) {
    FileReader reader;
    auto open_res = reader.open_file(path, chunk_size);
    if (!open_res) return open_res.error();

    if (reader.total_bytes() == 0) {
        return make_error(ErrorCode::IO_EMPTY_FILE, "File '" + std::string(path) + "' is empty.", std::string(path));
    }

    ValidationReport rep;
    rep.file_size_bytes = reader.total_bytes();
    SanParser parser(reader);
    SanLineRecord rec;
    Board board;

    while (true) {
        auto nxt = parser.next_line_moves(rec);
        if (!nxt) {
            ++rep.total_records;
            ++rep.error_count;
            print_error(nxt.error());
            if (max_errors > 0 && static_cast<int>(rep.error_count) >= max_errors) break;
            continue;
        }
        if (!nxt.value()) break;

        ++rep.total_records;
        board.reset();
        auto play = play_san_sequence(board, rec.san_moves);
        if (!play) {
            ++rep.error_count;
            ErrorInfo err = play.error();
            err.file_path = std::string(path);
            err.line = rec.line_number;
            print_error(err);
            if (max_errors > 0 && static_cast<int>(rep.error_count) >= max_errors) break;
            continue;
        }
        ++rep.valid_records;
    }

    if (!quiet) {
        print_progress("Validating SAN", reader.bytes_read(), reader.total_bytes(), rep.total_records, true);
    }
    return rep;
}

int run_validate_command(const ParsedCLI& cli) {
    if (cli.positional.empty()) {
        print_error(ErrorCode::CLI_MISSING_ARGUMENT, "Missing file path for 'validate'.",
                    "Usage: chess-books validate <file.epd|file.pgn|file.san> [--strict]");
        return 1;
    }

    const std::string& path = cli.positional[0];
    const bool strict = cli.has_option("strict");
    auto max_err_res = cli.get_int_option("max-errors", 20);
    if (!max_err_res) { print_error(max_err_res.error()); return 1; }

    const BookFileFormat fmt = detect_format_from_path(path);
    Result<ValidationReport> res = make_error(ErrorCode::INTERNAL_ERROR, "unreachable");

    if (fmt == BookFileFormat::EPD || fmt == BookFileFormat::FEN) {
        res = validate_epd_file(path, cli.chunk_size_bytes, max_err_res.value(), strict, cli.quiet);
    } else if (fmt == BookFileFormat::PGN) {
        res = validate_pgn_file(path, cli.chunk_size_bytes, max_err_res.value(), cli.quiet);
    } else if (fmt == BookFileFormat::SAN) {
        res = validate_san_file(path, cli.chunk_size_bytes, max_err_res.value(), cli.quiet);
    } else if (fmt == BookFileFormat::EPD_7Z) {
        auto name_res = parse_book_filename(path);
        if (!name_res) { print_error(name_res.error()); return 1; }
        print_info("Archive filename '" + extract_basename(path) + "' is valid; extract with 7z to validate inner EPD lines.");
        return 0;
    } else {
        print_error(ErrorCode::NAMING_INVALID_PATTERN, "Unsupported file format for '" + path + "'.",
                    "Supported formats: .epd, .epd.7z, .pgn, .san.");
        return 1;
    }

    if (!res) { print_error(res.error()); return 1; }
    const ValidationReport& rep = res.value();

    if (rep.error_count == 0 && rep.duplicate_count == 0 && (!strict || rep.passed())) {
        print_success("Validation passed: " + std::to_string(rep.valid_records) + " valid records in '" + path + "'.");
        return 0;
    }

    print_error(ErrorCode::EPD_INVALID_SYNTAX,
                "Validation failed (" + std::to_string(rep.error_count) + " errors, " +
                std::to_string(rep.duplicate_count) + " duplicates out of " +
                std::to_string(rep.total_records) + " records).");
    return 1;
}

int run_filter_command(const ParsedCLI& cli) {
    if (cli.positional.size() < 2) {
        print_error(ErrorCode::CLI_MISSING_ARGUMENT, "Missing <input> and <output> for 'filter'.",
                    "Usage: chess-books filter <input.epd> <output.epd> [options]");
        return 1;
    }

    const std::string& in_path = cli.positional[0];
    const std::string& out_path = cli.positional[1];

    PositionFilterConfig cfg;
    cfg.require_valid_c9_wdl = true;
    cfg.exclude_in_check = cli.has_option("no-check");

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

    ChessFilter filter;
    auto cfg_res = filter.configure(cfg);
    if (!cfg_res) { print_error(cfg_res.error()); return 1; }

    FileReader reader;
    auto open_res = reader.open_file(in_path, cli.chunk_size_bytes);
    if (!open_res) { print_error(open_res.error()); return 1; }

    Writer writer(nullptr, Writer::DEFAULT_BUFFER_SIZE, false);
    auto out_res = writer.open_file(out_path);
    if (!out_res) { print_error(out_res.error()); return 1; }

    EpdParser parser(reader);
    PosSet seen(cli.has_option("dedup") ? 65536 : 0);
    PosSet* seen_ptr = cli.has_option("dedup") ? &seen : nullptr;
    Board scratch;
    EpdView view;

    while (true) {
        auto nxt = parser.next_view(view);
        if (!nxt) continue;
        if (!nxt.value()) break;
        if (filter.evaluate_epd_view(view, view.wdl, scratch, seen_ptr, false) == FilterReason::ACCEPTED) {
            scratch.append_book_epd(writer, view.wdl);
            writer.newline();
        }
    }

    writer.close();
    if (writer.has_error()) {
        print_error(ErrorCode::IO_DISK_FULL, "Write error while saving '" + out_path + "'.");
        return 1;
    }
    if (!cli.quiet) filter.stats().print_summary("Filter Summary", out_stream());
    print_success("Filtered positions written to '" + out_path + "'.");
    return 0;
}

int run_info_command(const ParsedCLI& cli) {
    if (cli.positional.empty()) {
        print_error(ErrorCode::CLI_MISSING_ARGUMENT, "Missing file path for 'info'.",
                    "Usage: chess-books info <file>");
        return 1;
    }

    const std::string& path = cli.positional[0];
    const bool is_archive = detect_format_from_path(path) == BookFileFormat::EPD_7Z;

    FileReader reader;
    auto open_res = reader.open_file(path, cli.chunk_size_bytes, is_archive);
    if (!open_res) { print_error(open_res.error()); return 1; }

    std::uint64_t lines = 0;
    if (!is_archive) {
        std::string line;
        while (reader.next_line(line)) {
            if (!line.empty()) ++lines;
        }
    }

    Writer& out = out_stream();
    out.append_colored(ANSI::BOLD_CYAN, "File Info: ");
    out.append_line(path);
    out.append("  Size       : ");
    out.append_double(static_cast<double>(reader.total_bytes()) / (1024.0 * 1024.0), 2);
    out.append(" MiB");
    if (!is_archive && needs_7z_compression(reader.total_bytes())) {
        out.append_colored(ANSI::BOLD_YELLOW, " (over 400 MB -> must be .epd.7z)");
    }
    out.newline();
    if (!is_archive) {
        out.append("  Lines      : ");
        out.append_uint(lines);
        out.newline();
    }

    auto name_res = parse_book_filename(path);
    out.append("  Naming     : ");
    if (name_res) {
        out.append_colored(ANSI::BOLD_GREEN, "VALID");
        out.append(" (tier=");
        out.append(name_res.value().tier_label);
        out.append(", source=");
        out.append(name_res.value().source);
        out.append(")\n");
        if (!is_archive && name_res.value().count != lines) {
            print_warning("Filename count (" + std::to_string(name_res.value().count) +
                          ") differs from non-empty line count (" + std::to_string(lines) + ").");
        }
    } else {
        out.append_colored(ANSI::BOLD_YELLOW, "NON-STANDARD");
        out.append(" (");
        out.append(name_res.error().message);
        out.append(")\n");
    }
    out.flush();
    return 0;
}

int run_rename_command(const ParsedCLI& cli) {
    if (cli.positional.empty()) {
        print_error(ErrorCode::CLI_MISSING_ARGUMENT, "Missing file path for 'rename'.",
                    "Usage: chess-books rename <file.epd> [--source <tag>] [--dry-run]");
        return 1;
    }

    const std::string& path = cli.positional[0];
    const std::string source = cli.get_option("source", DEFAULT_SOURCE_TAG);

    FileReader reader;
    auto open_res = reader.open_file(path, cli.chunk_size_bytes);
    if (!open_res) { print_error(open_res.error()); return 1; }

    std::uint64_t lines = 0;
    std::string line;
    while (reader.next_line(line)) {
        if (!line.empty()) ++lines;
    }
    const bool compressed = detect_format_from_path(path) == BookFileFormat::EPD_7Z;
    reader.close();

    auto name_res = format_book_filename(lines, source, compressed);
    if (!name_res) { print_error(name_res.error()); return 1; }

    const fs::path src_p(path);
    const fs::path dst_p = src_p.has_parent_path() ? (src_p.parent_path() / name_res.value()) : fs::path(name_res.value());

    if (cli.dry_run) {
        print_info("[dry-run] " + src_p.string() + " -> " + dst_p.string());
        return 0;
    }

    std::error_code ec;
    std::filesystem::rename(src_p, dst_p, ec);
    if (ec) {
        print_error(ErrorCode::IO_WRITE_FAILED, "Failed to rename '" + src_p.string() + "' to '" + dst_p.string() + "'.");
        return 1;
    }

    print_success("Renamed '" + src_p.string() + "' -> '" + dst_p.string() + "'.");
    return 0;
}

int run_update_command(const ParsedCLI& cli) {
    const std::string books_dir = cli.get_option("books-dir", "books");
    const std::string mode = cli.subcommand.empty() ? "check" : cli.subcommand;

    if (!fs::exists(books_dir) || !fs::is_directory(books_dir)) {
        print_error(ErrorCode::IO_FILE_NOT_FOUND, "Books directory '" + books_dir + "' not found.",
                    "Pass --books-dir <path> or run from the repository root.");
        return 1;
    }

    std::uint64_t checked = 0, issues = 0;
    for (const auto& entry : fs::directory_iterator(books_dir)) {
        if (!entry.is_regular_file()) continue;
        const std::string p = entry.path().string();
        const BookFileFormat fmt = detect_format_from_path(p);
        if (fmt != BookFileFormat::EPD && fmt != BookFileFormat::EPD_7Z) continue;

        ++checked;
        auto name_res = parse_book_filename(p);
        if (!name_res) {
            ++issues;
            print_warning("Naming issue in " + p + ": " + name_res.error().message);
        }
        const std::uint64_t sz = entry.file_size();
        if (fmt == BookFileFormat::EPD && needs_7z_compression(sz)) {
            ++issues;
            print_warning("File " + p + " exceeds 400 MB and needs .epd.7z compression.");
        }
    }

    if (checked == 0) {
        print_info("No .epd or .epd.7z books found in '" + books_dir + "'.");
        return 0;
    }
    if (issues == 0) {
        print_success("Update [" + mode + "]: checked " + std::to_string(checked) + " books in '" + books_dir + "', all clean.");
        return 0;
    }
    print_warning("Update [" + mode + "]: found " + std::to_string(issues) + " issue(s) across " + std::to_string(checked) + " books.");
    return cli.has_option("strict") ? 1 : 0;
}

int run_perft_command(const ParsedCLI& cli) {
    int depth = 5;
    if (!cli.positional.empty()) {
        const std::string& d = cli.positional[0];
        auto [ptr, ec] = std::from_chars(d.data(), d.data() + d.size(), depth);
        if (ec != std::errc() || ptr != d.data() + d.size() || depth < 1 || depth > 8) {
            print_error(ErrorCode::CLI_INVALID_ARGUMENT, "Invalid perft depth '" + d + "'.", "Use a depth between 1 and 8.");
            return 1;
        }
    }
    const std::string fen = cli.get_option("fen", Board::STARTPOS_FEN);
    return run_perft_benchmark(depth, fen, out_stream());
}

}  // namespace chess_books