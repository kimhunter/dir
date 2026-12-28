#include "config_parser.hpp"
#include "file_scanner.hpp"
#include "json_formatter.hpp"
#include "output_formatter.hpp"
#include "terminal.hpp"
#include <algorithm>
#include <iostream>
#include <memory>

#include <print>
#include <string_view>
#include <vector>
using namespace std;

int main(int argc, char* argv[])
{
#if 0
    // Configuration validations
    println("is_tty = {}", dir::is_tty());
#endif

#pragma clang unsafe_buffer_usage begin
    const std::span<char*> arg_span(argv, static_cast<std::size_t>(argc));
#pragma clang unsafe_buffer_usage end

    // Parse command line arguments
    const vector<string_view> args(arg_span.begin() + 1, arg_span.end());
    string parse_error;
    dir::Config config = dir::ConfigParser::parse(args, parse_error);

    // Usage errors (e.g. --sort=bogus) abort before any listing, like ls exit 2
    if (!parse_error.empty())
    {
        cerr << parse_error << "\n";
        return 2;
    }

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

    // Report per-path failures (missing, permission denied) like ls does
    for (const auto& [path, message] : scanner->errors())
        dir::OutputFormatter::print_error(path, message);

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

    return scanner->errors().empty() ? 0 : 1;
}
