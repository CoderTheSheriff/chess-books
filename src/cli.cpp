#include "cli.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <limits>

namespace chess_books {

namespace {

std::string to_lower_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char c : sv) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

std::size_t levenshtein_distance(std::string_view a, std::string_view b) {
    const std::size_t n = a.size(), m = b.size();
    if (n == 0) return m;
    if (m == 0) return n;

    std::vector<std::size_t> prev(m + 1), curr(m + 1);
    for (std::size_t j = 0; j <= m; ++j) prev[j] = j;

    for (std::size_t i = 1; i <= n; ++i) {
        curr[0] = i;
        for (std::size_t j = 1; j <= m; ++j) {
            const std::size_t cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            curr[j] = std::min({prev[j] + 1, curr[j - 1] + 1, prev[j - 1] + cost});
        }
        std::swap(prev, curr);
    }
    return prev[m];
}

}  // namespace

bool ParsedCLI::has_option(std::string_view key) const {
    return options.find(std::string(key)) != options.end();
}

std::string ParsedCLI::get_option(std::string_view key, std::string_view fallback) const {
    auto it = options.find(std::string(key));
    return it == options.end() ? std::string(fallback) : it->second;
}

Result<int> ParsedCLI::get_int_option(std::string_view key, int fallback) const {
    auto it = options.find(std::string(key));
    if (it == options.end()) return fallback;
    int val = 0;
    const std::string& s = it->second;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
    if (ec != std::errc() || ptr != s.data() + s.size()) {
        return make_error(ErrorCode::CLI_INVALID_ARGUMENT,
                          "Invalid integer for --" + std::string(key) + ": '" + s + "'", s);
    }
    return val;
}

const std::vector<CommandSpec>& get_command_registry() {
    static const std::vector<CommandSpec> registry = {
        {
            Command::CONVERT,
            "convert",
            "conv",
            "Convert PGN or SAN files to EPD",
            "chess-books convert <pgn2epd|san2epd|clean> <input> [output] [options]",
            {
                {"-o, --output <path>", "Output path (auto-named if omitted)"},
                {"--source <tag>",      "Source tag (default: unk)"},
                {"--ply <min:max>",     "Ply window to extract (defaults to final pos)"},
                {"--max-per-game <N>",  "Max positions per game (0 = all)"},
                {"--final-only",        "Emit only final position of each game/line"},
                {"--default-wdl <wdl>", "Fallback WDL when missing (default: *)"},
                {"--require-wdl",       "Drop games/lines without a result"},
                {"--min-elo <N>",       "Min player Elo (pgn2epd only)"},
                {"--min-pieces <N>",    "Min pieces on board (2..32)"},
                {"--no-check",          "Skip positions in check"},
                {"--no-terminal",       "Skip checkmate, stalemate, and dead draws"},
                {"--strict",            "Stop on first bad game/line"},
                {"--chunk-mb <N>",      "Read buffer size in MiB (default: 4)"}
            },
            {
                "chess-books convert pgn2epd games.pgn --source selfgen",
                "chess-books convert pgn2epd games.pgn --ply 8:16 --min-elo 2600",
                "chess-books convert san2epd lines.san --source twic"
            }
        },
        {
            Command::CLEAN,
            "clean",
            "dedup, epd-clean",
            "Validate, deduplicate, and clean EPD/FEN files",
            "chess-books clean <input.epd> [output.epd] [options]",
            {
                {"-o, --output <path>",  "Output path (auto-named if omitted)"},
                {"--source <tag>",       "Source tag for auto-naming (default: unk)"},
                {"--default-wdl <wdl>",  "Fallback WDL if c9 is missing (default: *)"},
                {"--require-wdl",        "Reject lines without c9 WDL"},
                {"--min-pieces <N>",     "Min pieces on board (2..32)"},
                {"--max-pieces <N>",     "Max pieces on board (2..32)"},
                {"--max-imbalance <N>",  "Max material diff in pawns"},
                {"--no-check",           "Skip positions in check"},
                {"--no-terminal",        "Skip checkmate, stalemate, and dead draws"},
                {"--strict",             "Stop on first bad/illegal line"},
                {"--chunk-mb <N>",       "Read buffer size in MiB (default: 4)"}
            },
            {
                "chess-books clean uho.epd clean.epd --source uho",
                "chess-books clean raw.epd --source selfgen --min-pieces 14 --no-check"
            }
        },
        {
            Command::VALIDATE,
            "validate",
            "val, check",
            "Validate book filename, format, dedup, and legality",
            "chess-books validate <file> [options]",
            {
                {"--strict",            "Fail on warnings or non-standard lines"},
                {"--max-errors <N>",    "Stop after N errors (default: 20)"},
                {"--chunk-mb <N>",      "Read buffer size in MiB (default: 4)"}
            },
            {
                "chess-books validate books/1000000-large-selfgen.epd",
                "chess-books validate games.pgn --strict"
            }
        },
        {
            Command::FILTER,
            "filter",
            "flt",
            "Filter EPD positions by pieces, material, eval, or check",
            "chess-books filter <input> <output> [options]",
            {
                {"--min-pieces <N>",    "Min pieces on board (2..32)"},
                {"--max-pieces <N>",    "Max pieces on board (2..32)"},
                {"--max-imbalance <N>", "Max material diff in pawns"},
                {"--eval <min:max>",    "Centipawn eval window, e.g. -150:150"},
                {"--no-check",          "Skip positions in check"},
                {"--dedup",             "Drop duplicate positions"}
            },
            {
                "chess-books filter books/1000000-large-selfgen.epd out.epd --min-pieces 16 --no-check"
            }
        },
        {
            Command::INFO,
            "info",
            "stat, stats",
            "Show book naming status, size, and line count",
            "chess-books info <file> [options]",
            {
                {"--chunk-mb <N>",      "Read buffer size in MiB (default: 4)"}
            },
            {
                "chess-books info books/1000000-large-selfgen.epd"
            }
        },
        {
            Command::RENAME,
            "rename",
            "name",
            "Rename a book to '[positions]-[size]-[source].epd'",
            "chess-books rename <file> [--source <tag>] [--dry-run]",
            {
                {"--source <tag>",      "Lowercase source tag (default: unk)"},
                {"--dry-run",           "Show target name without renaming"}
            },
            {
                "chess-books rename raw.epd --source twic --dry-run"
            }
        },
        {
            Command::UPDATE,
            "update",
            "up, upgrade",
            "Check books directory for naming and size issues",
            "chess-books update [books|index|check] [options]",
            {
                {"--dry-run",           "Show planned updates without changing files"},
                {"--books-dir <dir>",   "Books directory (default: books)"},
                {"--strict",            "Exit non-zero if any issues are found"}
            },
            {
                "chess-books update check",
                "chess-books update books --books-dir books"
            }
        },
        {
            Command::PERFT,
            "perft",
            "bench",
            "Run movegen perft benchmark",
            "chess-books perft [depth] [--fen \"<FEN>\"]",
            {
                {"--fen <FEN>",         "Starting FEN (default: startpos)"}
            },
            {
                "chess-books perft 5",
                "chess-books perft 4 --fen \"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1\""
            }
        },
        {
            Command::GUIDE,
            "guide",
            "rules, docs",
            "Print quickstart guide",
            "chess-books guide",
            {},
            {
                "chess-books guide"
            }
        },
        {
            Command::HELP,
            "help",
            "h",
            "Show help for a command",
            "chess-books help [command]",
            {},
            {
                "chess-books help",
                "chess-books help convert"
            }
        },
        {
            Command::VERSION,
            "version",
            "ver",
            "Print version info",
            "chess-books version",
            {},
            {
                "chess-books version"
            }
        }
    };
    return registry;
}

Command parse_command_name(std::string_view name) noexcept {
    const std::string lower = to_lower_ascii(name);
    if (lower == "convert"  || lower == "conv")                             return Command::CONVERT;
    if (lower == "clean"    || lower == "dedup" || lower == "epd-clean")    return Command::CLEAN;
    if (lower == "validate" || lower == "val" || lower == "check")          return Command::VALIDATE;
    if (lower == "filter"   || lower == "flt")                              return Command::FILTER;
    if (lower == "info"     || lower == "stat" || lower == "stats")         return Command::INFO;
    if (lower == "rename"   || lower == "name")                             return Command::RENAME;
    if (lower == "update"   || lower == "up" || lower == "upgrade")         return Command::UPDATE;
    if (lower == "perft"    || lower == "bench")                            return Command::PERFT;
    if (lower == "guide"    || lower == "rules" || lower == "docs")         return Command::GUIDE;
    if (lower == "help"     || lower == "h" || lower == "-h" || lower == "--help")       return Command::HELP;
    if (lower == "version"  || lower == "ver" || lower == "-v" || lower == "--version")  return Command::VERSION;
    return Command::NONE;
}

std::string_view command_to_string(Command cmd) noexcept {
    switch (cmd) {
        case Command::NONE:     return "none";
        case Command::CONVERT:  return "convert";
        case Command::CLEAN:    return "clean";
        case Command::VALIDATE: return "validate";
        case Command::FILTER:   return "filter";
        case Command::INFO:     return "info";
        case Command::RENAME:   return "rename";
        case Command::UPDATE:   return "update";
        case Command::PERFT:    return "perft";
        case Command::GUIDE:    return "guide";
        case Command::HELP:     return "help";
        case Command::VERSION:  return "version";
    }
    return "none";
}

std::string suggest_command(std::string_view unknown_cmd) {
    const std::string lower = to_lower_ascii(unknown_cmd);
    std::size_t best_dist = std::numeric_limits<std::size_t>::max();
    std::string best_name;

    for (const auto& spec : get_command_registry()) {
        const std::size_t d = levenshtein_distance(lower, spec.name);
        if (d < best_dist) {
            best_dist = d;
            best_name = std::string(spec.name);
        }
    }
    return best_dist <= 3 ? best_name : std::string{};
}

Result<ParsedCLI> parse_cli(int argc, const char* const* argv) {
    ParsedCLI parsed;
    if (argc <= 1) {
        parsed.command = Command::HELP;
        return parsed;
    }

    int idx = 1;
    while (idx < argc) {
        const std::string_view arg(argv[idx]);
        if (arg == "--no-color") { parsed.force_no_color = true; ++idx; }
        else if (arg == "--color") { parsed.force_color = true; ++idx; }
        else if (arg == "--quiet" || arg == "-q") { parsed.quiet = true; ++idx; }
        else if (arg == "--verbose") { parsed.verbose = true; ++idx; }
        else break;
    }

    if (idx >= argc) {
        parsed.command = Command::HELP;
        return parsed;
    }

    const std::string_view cmd_token(argv[idx++]);
    parsed.command = parse_command_name(cmd_token);
    if (parsed.command == Command::NONE) {
        const std::string suggestion = suggest_command(cmd_token);
        std::string hint = suggestion.empty()
            ? std::string("Run 'chess-books help' to list all commands.")
            : ("Did you mean '" + suggestion + "'? Run 'chess-books help' for all commands.");
        return make_error(
            ErrorCode::CLI_UNKNOWN_COMMAND,
            "Unknown command: '" + std::string(cmd_token) + "'",
            std::string(cmd_token),
            std::move(hint)
        );
    }

    while (idx < argc) {
        const std::string_view arg(argv[idx]);

        if (arg == "-h" || arg == "--help") {
            if (parsed.command != Command::HELP) {
                parsed.subcommand = std::string(command_to_string(parsed.command));
                parsed.command = Command::HELP;
            }
            ++idx;
            continue;
        }
        if (arg == "--no-color") { parsed.force_no_color = true; ++idx; continue; }
        if (arg == "--color")    { parsed.force_color = true; ++idx; continue; }
        if (arg == "--quiet" || arg == "-q") { parsed.quiet = true; ++idx; continue; }
        if (arg == "--verbose")  { parsed.verbose = true; ++idx; continue; }
        if (arg == "--dry-run")  { parsed.dry_run = true; parsed.options["dry-run"] = "true"; ++idx; continue; }

        if (arg.size() >= 2 && arg[0] == '-' && arg[1] == '-') {
            const std::size_t eq = arg.find('=');
            std::string key, val;
            if (eq != std::string_view::npos) {
                key = std::string(arg.substr(2, eq - 2));
                val = std::string(arg.substr(eq + 1));
            } else {
                key = std::string(arg.substr(2));
                const bool takes_value =
                    (key == "output" || key == "source" || key == "ply" ||
                     key == "chunk-mb" || key == "perft" || key == "max-errors" ||
                     key == "min-pieces" || key == "max-pieces" || key == "max-imbalance" ||
                     key == "min-elo" || key == "max-elo" || key == "eval" ||
                     key == "books-dir" || key == "eco" || key == "default-wdl" ||
                     key == "fen" || key == "max-ram-entries" || key == "max-per-game");
                if (takes_value) {
                    if (idx + 1 >= argc) {
                        return make_error(ErrorCode::CLI_MISSING_ARGUMENT, "Option '--" + key + "' requires a value.", std::string(arg));
                    }
                    val = argv[++idx];
                } else {
                    val = "true";
                }
            }

            if (key == "chunk-mb") {
                std::uint64_t mb = 0;
                auto [ptr, ec] = std::from_chars(val.data(), val.data() + val.size(), mb);
                if (ec != std::errc() || ptr != val.data() + val.size() || mb == 0 || mb > 1024) {
                    return make_error(ErrorCode::CLI_INVALID_ARGUMENT, "Invalid --chunk-mb value: '" + val + "'", val,
                                      "Use a size between 1 and 1024 MiB.");
                }
                parsed.chunk_size_bytes = static_cast<std::size_t>(mb) * 1024 * 1024;
            }
            parsed.options[std::move(key)] = std::move(val);
            ++idx;
            continue;
        }

        if (arg == "-o") {
            if (idx + 1 >= argc) {
                return make_error(ErrorCode::CLI_MISSING_ARGUMENT, "Option '-o' requires a path.", "-o");
            }
            parsed.options["output"] = argv[++idx];
            ++idx;
            continue;
        }

        if (arg.size() > 1 && arg[0] == '-') {
            return make_error(ErrorCode::CLI_INVALID_FLAG, "Unknown short flag: '" + std::string(arg) + "'", std::string(arg),
                              "Run 'chess-books help " + std::string(command_to_string(parsed.command)) + "' for valid options.");
        }

        if (parsed.subcommand.empty() &&
            (parsed.command == Command::CONVERT ||
             parsed.command == Command::UPDATE ||
             parsed.command == Command::HELP)) {
            parsed.subcommand = std::string(arg);
        } else {
            parsed.positional.emplace_back(arg);
        }
        ++idx;
    }

    return parsed;
}

void apply_cli_globals(const ParsedCLI& cli) noexcept {
    if (cli.force_no_color) set_color_enabled(false);
    else if (cli.force_color) set_color_enabled(true);

    if (cli.quiet) set_min_log_level(LogLevel::WARNING);
    else if (cli.verbose) set_min_log_level(LogLevel::DEBUG);
}

void print_version(Writer& out) {
    out.append_colored(ANSI::BOLD_CYAN, APP_NAME);
    out.append(" ");
    out.append_colored(ANSI::BOLD_GREEN, "v");
    out.append_colored(ANSI::BOLD_GREEN, APP_VERSION);
    out.newline();
    out.append("Copyright (C) 2026 The chess-books contributors");
    out.newline();
    out.append("This is free software licensed under the Creative Commons");
    out.newline();
    out.append("Zero License. See the LICENSE file for more information.");
    out.newline();
    out.flush();
}

void print_guide(Writer& out) {
    out.append_colored(ANSI::BOLD_CYAN, "chess-books Guide\n\n");

    out.append_colored(ANSI::BOLD_YELLOW, "1. Book Naming\n");
    out.append("   Format: ");
    out.append_colored(ANSI::BOLD_WHITE, "[positions]-[size]-[source].epd");
    out.append(" (or ");
    out.append_colored(ANSI::BOLD_WHITE, ".epd.7z");
    out.append(" if over 400 MB)\n");
    out.append("   Min positions: 1000 unique lines, plain integer\n");
    out.append("   Source: lowercase tag (selfgen, lichess, twic, or unk)\n");
    out.append("   Sizes:\n");
    out.append("     - small  : 1000 - 75000\n");
    out.append("     - medium : 75001 - 750000\n");
    out.append("     - large  : 750001 - 7500000\n");
    out.append("     - huge   : 7500001+\n\n");

    out.append_colored(ANSI::BOLD_YELLOW, "2. EPD Line Format\n");
    out.append_colored(ANSI::CYAN, "     <FEN> <w|b> <castling> <ep> c9 \"<WDL>\";\n");
    out.append("   WDL: 1-0, 0-1, 1/2-1/2, or * (in-progress/unknown)\n\n");

    out.append_colored(ANSI::BOLD_YELLOW, "3. Workflow\n");
    out.append_colored(ANSI::DIM, "   $ ");
    out.append_colored(ANSI::GREEN, "chess-books convert pgn2epd games.pgn --source selfgen\n");
    out.append_colored(ANSI::DIM, "   $ ");
    out.append_colored(ANSI::GREEN, "chess-books clean raw.epd --source selfgen\n");
    out.append_colored(ANSI::DIM, "   $ ");
    out.append_colored(ANSI::GREEN, "chess-books validate books/1000000-large-selfgen.epd\n");
    out.flush();
}

void print_help(std::string_view command_name, Writer& out) {
    const auto& registry = get_command_registry();

    if (!command_name.empty()) {
        const Command target = parse_command_name(command_name);
        for (const auto& spec : registry) {
            if (spec.id == target) {
                out.append_colored(ANSI::BOLD_CYAN, APP_NAME);
                out.append(" ");
                out.append_colored(ANSI::BOLD_WHITE, spec.name);
                out.append(" - ");
                out.append(spec.summary);
                out.newline();
                out.newline();

                out.append_colored(ANSI::BOLD_YELLOW, "USAGE:\n  ");
                out.append(spec.usage);
                out.newline();
                out.newline();

                if (!spec.aliases.empty()) {
                    out.append_colored(ANSI::BOLD_YELLOW, "ALIASES: ");
                    out.append(spec.aliases);
                    out.newline();
                    out.newline();
                }

                if (!spec.options.empty()) {
                    out.append_colored(ANSI::BOLD_YELLOW, "OPTIONS:\n");
                    for (const auto& opt : spec.options) {
                        out.append("  ");
                        out.append_colored(ANSI::BOLD_GREEN, opt.flag);
                        const std::size_t pad = opt.flag.size() < 24 ? (24 - opt.flag.size()) : 2;
                        out.append_repeat(' ', pad);
                        out.append(opt.description);
                        out.newline();
                    }
                    out.newline();
                }

                if (!spec.examples.empty()) {
                    out.append_colored(ANSI::BOLD_YELLOW, "EXAMPLES:\n");
                    for (std::string_view ex : spec.examples) {
                        out.append_colored(ANSI::DIM, "  $ ");
                        out.append_colored(ANSI::CYAN, ex);
                        out.newline();
                    }
                }
                out.flush();
                return;
            }
        }

        const std::string suggestion = suggest_command(command_name);
        print_error(
            ErrorCode::CLI_UNKNOWN_COMMAND,
            "No help entry for command '" + std::string(command_name) + "'.",
            suggestion.empty() ? "Run 'chess-books help' to view all commands."
                               : "Did you mean 'chess-books help " + suggestion + "'?",
            out
        );
        return;
    }

    out.append_colored(ANSI::BOLD_CYAN, APP_NAME);
    out.append(" ");
    out.append_colored(ANSI::BOLD_GREEN, "v");
    out.append_colored(ANSI::BOLD_GREEN, APP_VERSION);
    out.append(" - chess book toolkit\n\n");

    out.append_colored(ANSI::BOLD_YELLOW, "USAGE:\n  chess-books ");
    out.append_colored(ANSI::BOLD_GREEN, "<command>");
    out.append(" [arguments] [options]\n\n");

    out.append_colored(ANSI::BOLD_YELLOW, "COMMANDS:\n");
    for (const auto& spec : registry) {
        out.append("  ");
        out.append_colored(ANSI::BOLD_GREEN, spec.name);
        const std::size_t pad = spec.name.size() < 12 ? (12 - spec.name.size()) : 2;
        out.append_repeat(' ', pad);
        out.append(spec.summary);
        out.newline();
    }
    out.newline();

    out.append_colored(ANSI::BOLD_YELLOW, "GLOBAL OPTIONS:\n");
    out.append("  ");
    out.append_colored(ANSI::BOLD_GREEN, "--chunk-mb <N>");
    out.append("          Read buffer size in MiB (default: 4)\n");
    out.append("  ");
    out.append_colored(ANSI::BOLD_GREEN, "--no-color / --color");
    out.append("    Disable or force ANSI colors\n");
    out.append("  ");
    out.append_colored(ANSI::BOLD_GREEN, "--quiet / --verbose");
    out.append("     Control log verbosity\n\n");

    out.append_colored(ANSI::BOLD_BLUE, "HINT: ");
    out.append("Run 'chess-books guide' or 'chess-books help <command>' for details.\n");
    out.flush();
}

}  // namespace chess_books