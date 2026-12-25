#include "config_parser.hpp"
#include "file_scanner.hpp"
#include "json_formatter.hpp"
#include "output_formatter.hpp"
#include "terminal.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

using namespace std;

int main(int argc, char *argv[])
{

    const vector<string_view> args = [argv, argc]
    {
        vector<string_view> a;
        for (int i = 1; i < argc; i++)
        {
            a.emplace_back(argv[i]);
        }
        return a;
    }();

    // Parse command line arguments
    //    const vector<string_view> args(argv + 1, argv + argc);
    dir::Config config = dir::ConfigParser::parse(args);

    // Only emit color codes when writing to a terminal (e.g. not when piped)
    if (!dir::is_tty(STDOUT_FILENO))
        config.use_colors = false;

    if (config.show_help)
    {
        dir::ConfigParser::print_usage(argv[0]);
        return 0;
    }

    // Create file scanner
    auto scanner = make_unique<dir::FileScanner>();

    // Scan files
    auto files = scanner->scan_paths(config);

    // Filter files based on config
    files = scanner->filter_files(files, config);

    // Sort files
    scanner->sort_files(files, config);

    // Format and output
    if (config.output_json)
    {
        dir::JsonFormatter::format(files);
    }
    else
    {
        auto formatter = make_unique<dir::OutputFormatter>();
        formatter->format(files, config);
    }

    return 0;
}
