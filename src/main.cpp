#include "cli.h"
#include "converters/pgn_to_epd.h"
#include "converters/san_to_epd.h"
#include "validate.h"

namespace chess_books {
int run_epd_cleaner(const ParsedCLI& cli);  // defined in src/converters/epd_cleaner.cpp
}

int main(int argc, char** argv) {
    using namespace chess_books;

    auto cli_res = parse_cli(argc, argv);
    if (!cli_res) {
        print_error(cli_res.error());
        return 1;
    }

    const ParsedCLI& cli = cli_res.value();
    apply_cli_globals(cli);

    switch (cli.command) {
        case Command::CONVERT:
            if (cli.subcommand == "pgn2epd" || cli.subcommand == "pgn") return run_pgn_to_epd(cli);
            if (cli.subcommand == "san2epd" || cli.subcommand == "san") return run_san_to_epd(cli);
            if (cli.subcommand == "clean") return run_epd_cleaner(cli);
            print_error(ErrorCode::CLI_UNKNOWN_COMMAND,
                        "Unknown convert mode '" + cli.subcommand + "'.",
                        "Use 'pgn2epd', 'san2epd', or 'clean'.");
            return 1;

        case Command::CLEAN:    return run_epd_cleaner(cli);
        case Command::VALIDATE: return run_validate_command(cli);
        case Command::FILTER:   return run_filter_command(cli);
        case Command::INFO:     return run_info_command(cli);
        case Command::RENAME:   return run_rename_command(cli);
        case Command::UPDATE:   return run_update_command(cli);
        case Command::PERFT:    return run_perft_command(cli);
        case Command::GUIDE:    print_guide(); return 0;
        case Command::VERSION:  print_version(); return 0;
        case Command::HELP:
        case Command::NONE:     print_help(cli.subcommand); return 0;
    }
    return 0;
}