#ifndef CLI_H
#define CLI_H

#include "utils/error_handling.h"
#include "utils/naming.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace chess_books {

inline constexpr std::string_view APP_NAME    = "chess-books.exe (Built by chess-books contributors)";
inline constexpr std::string_view APP_VERSION = "1.0.0";

enum class Command : std::uint8_t {
    NONE = 0,
    CONVERT,
    CLEAN,
    VALIDATE,
    FILTER,
    INFO,
    RENAME,
    UPDATE,
    PERFT,
    GUIDE,
    HELP,
    VERSION
};

struct CommandOptionSpec {
    std::string_view flag;
    std::string_view description;
};

struct CommandSpec {
    Command id = Command::NONE;
    std::string_view name;
    std::string_view aliases;
    std::string_view summary;
    std::string_view usage;
    std::vector<CommandOptionSpec> options;
    std::vector<std::string_view> examples;
};

struct ParsedCLI {
    Command command = Command::NONE;
    std::string subcommand;
    std::vector<std::string> positional;
    std::unordered_map<std::string, std::string> options;

    std::size_t chunk_size_bytes = 4 * 1024 * 1024;
    bool dry_run = false;
    bool quiet = false;
    bool verbose = false;
    bool force_no_color = false;
    bool force_color = false;

    [[nodiscard]] bool has_option(std::string_view key) const;
    [[nodiscard]] std::string get_option(std::string_view key, std::string_view fallback = {}) const;
    [[nodiscard]] Result<int> get_int_option(std::string_view key, int fallback) const;
};

[[nodiscard]] const std::vector<CommandSpec>& get_command_registry();
[[nodiscard]] Command parse_command_name(std::string_view name) noexcept;
[[nodiscard]] std::string_view command_to_string(Command cmd) noexcept;
[[nodiscard]] std::string suggest_command(std::string_view unknown_cmd);

[[nodiscard]] Result<ParsedCLI> parse_cli(int argc, const char* const* argv);
void apply_cli_globals(const ParsedCLI& cli) noexcept;

void print_help(std::string_view command_name = {}, Writer& out = out_stream());
void print_guide(Writer& out = out_stream());
void print_version(Writer& out = out_stream());

}  // namespace chess_books

#endif  // #ifndef CLI_H