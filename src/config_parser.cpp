#include "config_parser.hpp"

#include <algorithm>
#include <format>
#include <iostream>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

using namespace std;

namespace dir
{

// Parse --sort=VALUE and return the SortOrder, or nullopt for invalid values
std::optional<Config::SortOrder> ConfigParser::parse_sort_option(std::string_view value)
{
    if (value == "name")
        return Config::SortOrder::Name;
    if (value == "size")
        return Config::SortOrder::Size;
    if (value == "time")
        return Config::SortOrder::Time;
    if (value == "extension")
        return Config::SortOrder::Type;
    return {};
}

Config ConfigParser::parse(const std::vector<string_view>& args, std::string& error)
{
    error.clear();
    Config config{};

    bool lone_h = false; // -h on its own asks for help, but -lah (or -h with paths) is just
                         // human-readable sizes

    bool options_done = false; // after "--" everything is a path, even if it looks like an option

    size_t i = 0;
    while (i < args.size())
    {
        const auto& arg = args[i];

        if (options_done)
        {
            config.paths.emplace_back(arg);
            ++i;
            continue;
        }

        if (arg == "--")
        {
            options_done = true;
            ++i;
            continue;
        }

        if (arg == "-h")
        {
            lone_h = true; // still handled below as the -h flag
        }

        // Long options
        if (arg == "--help")
        {
            config.show_help = true;
            ++i;
            continue;
        }

        if (arg == "--float")
        {
            config.show_float_size = true;
            ++i;
            continue;
        }

        if (arg == "--long-date")
        {
            config.show_long_date = true;
            ++i;
            continue;
        }

        if (arg == "--short")
        {
            config.short_names = true;
            ++i;
            continue;
        }

        if (arg == "--json")
        {
            config.output_json = true;
            ++i;
            continue;
        }

        if (arg == "--no-group")
        {
            config.show_group = false;
            ++i;
            continue;
        }

        if (arg == "--no-color")
        {
            config.use_colors = false;
            ++i;
            continue;
        }

        if (arg.starts_with("--date="))
        {
            string_view value = arg.substr(7);
            if (value == "m" || value == "modified")
            {
                config.date_field = DateField::Modified;
            }
            else if (value == "c" || value == "created")
            {
                config.date_field = DateField::Created;
            }
            else if (value == "a" || value == "accessed")
            {
                config.date_field = DateField::Accessed;
            }
            else
            {
                error = std::format("dir: invalid --date value '{}' (expected c, m or a)", value);
                return config;
            }
            ++i;
            continue;
        }

        if (arg.starts_with("--sort="))
        {
            string_view value = arg.substr(7);
            if (auto order = parse_sort_option(value))
            {
                config.sort_order = *order;
            }
            else
            {
                error = std::format("dir: invalid --sort value '{}' (expected name, size, time, or extension)", value);
                return config;
            }
            ++i;
            continue;
        }

        if (arg == "--reverse" || arg == "-r")
        {
            config.reverse_sort = true;
            ++i;
            continue;
        }

        // Short options (combine like ls)
        if (arg.starts_with('-') && arg.size() > 1 && !arg.starts_with("--"))
        {
            const string_view flags = arg.substr(1);

            for (char flag : flags)
            {
                switch (flag)
                {
                    case 'l':
                        config.show_long_format = true;
                        break;
                    case 'a':
                        config.show_all = true;
                        config.show_dot_entries = true;
                        break;
                    case 'A':
                        // Like -a but without . and ..
                        config.show_all = true;
                        config.show_dot_entries = false;
                        break;
                    case 'G':
                        config.show_classified = true;
                        break;
                    case 'g':
                        config.show_group = true;
                        break;
                    case 'h':
                        config.show_human_readable = true;
                        break;
                    case 'i':
                        config.show_inode = true;
                        break;
                    case 'd':
                        config.show_directory_only = true;
                        break;
                    case 's':
                        config.show_total_size = true;
                        break;
                    case 'n':
                        // Numeric owner/group IDs (the group column stays visible)
                        config.show_numeric_ids = true;
                        break;
                    case 'S':
                        config.sort_order = Config::SortOrder::Size;
                        break;
                    case 't':
                        config.sort_order = Config::SortOrder::Time;
                        break;
                    case 'U':
                        config.sort_order = Config::SortOrder::Time;
                        break;
                    case 'x':
                        config.sort_order = Config::SortOrder::Type;
                        break;
                    case 'r':
                        config.reverse_sort = true;
                        break;
                    case 'C':
                        // Column format (not supported)
                        break;
                    case '1':
                        // Single column (not supported)
                        break;
                    case 'b':
                        // Escape non-printable chars (not supported)
                        break;
                    case 'B':
                        // Quote names (not supported)
                        break;
                    case 'f':
                        // No sorting, show . files (implies -a)
                        config.show_all = true;
                        config.show_dot_entries = true;
                        config.sort_order = Config::SortOrder::None;
                        break;
                    case 'p':
                        // Append / for directories (shown by default)
                        break;
                    case 'F':
                        config.show_full_path = true;
                        break;
                    case 'L':
                        // Follow symlinks (not supported)
                        break;
                    case 'H':
                        // Don't follow symlinks (default)
                        break;
                    case 'k':
                        // Block size in KB (not supported)
                        break;
                    default:
                        // Unknown flag, ignore
                        break;
                }
            }

            ++i;
            continue;
        }

        // Positional argument (path)
        config.paths.push_back(string(arg));
        ++i;
    }

    if (lone_h && config.paths.empty() && !config.show_directory_only)
    {
        config.show_help = true;
    }

    return config;
}

// Excluded from llvm-cov: pure help text, nothing to assert on
void ConfigParser::print_usage(const char* program_name) NO_COVERAGE
{
    cout << "Usage: " << program_name << " [OPTION]... [FILE]...\n";
    cout << "List directory contents in long format (ls -lah) by default.\n\n";
    cout << "Options:\n";
    cout << "  -l          long format (default)\n";
    cout << "  -a          show all files including hidden (default)\n";
    cout << "  -A          like -a, but without . and ..\n";
    cout << "  -h          human-readable sizes (default)\n";
    cout << "  -G          classify files with colors (default)\n";
    cout << "  -g          show group (default)\n";
    cout << "  -i          show inode numbers\n";
    cout << "  -d          show directory itself, not contents\n";
    cout << "  -s          show total size (default)\n";
    cout << "  -F          print full paths instead of names\n";
    cout << "  -r, --reverse   reverse sort order\n";
    cout << "  -n          show numeric owner/group IDs\n";
    cout << "  -S          sort by size\n";
    cout << "  -t          sort by modification time\n";
    cout << "  -x          sort by extension\n";
    cout << "  --date=WHEN which time to show and sort by: c (created), m (modified, default), a "
            "(accessed)\n";
    cout << "  --long-date show full ISO8601 dates\n";
    cout << "  --short     print only names, one per line (honours -F, -A, -d, sorting and "
            "colors)\n";
    cout << "  --json      pretty-printed JSON output (raw sizes, UTC ISO8601 dates plus "
            "*_unix_ms)\n";
    cout << "  --float     show floating point sizes\n";
    cout << "  --no-group  don't show group\n";
    cout << "  --no-color  disable color output\n";
    cout << "  -h, --help  show this help\n";
    cout << "  --          end of options: everything after it is a path (e.g. dir -- -a)\n";
}

} // namespace dir
