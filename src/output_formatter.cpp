#include "output_formatter.hpp"
#include <algorithm>
#include <format>
#include <iostream>
#include <print>
#include <ranges>
#include <string>
#include <vector>

using namespace std;

namespace dir
{

ColorManager& ColorManager::instance()
{
    static ColorManager inst;
    return inst;
}

string_view ColorManager::get_color(FileType type) const
{
    switch (type)
    {
        case FileType::Directory:
            return ansi::cyan;
        case FileType::Symlink:
            return ansi::magenta;
        case FileType::Socket:
            return ansi::magenta;
        case FileType::FIFO:
            return ansi::magenta;
        case FileType::BlockDevice:
            return ansi::cyan;
        case FileType::CharDevice:
            return ansi::cyan;
        case FileType::Regular:
        default:
            return ansi::white;
    }
}

string_view ColorManager::get_color(const FileAttributes& file) const { return get_color(file.type); }

string_view ColorManager::get_color(const string& name) const
{
    if (name.ends_with('/'))
        return ansi::cyan;

    if (const auto ext_pos = name.rfind('.'); ext_pos != string::npos)
    {
        const string ext = name.substr(ext_pos + 1);
        if (ext == "sh" || ext == "bash" || ext == "zsh" || ext == "c" || ext == "cpp" || ext == "h" || ext == "o"
            || ext == "a" || ext == "bin" || ext == "exe")
            return ansi::green;
    }

    return ansi::white;
}

// Compute dynamic column widths from the exact strings that will be rendered,
// so widths can never disagree with the output.
ColWidths OutputFormatter::compute_widths(const vector<RowFields>& rows)
{
    // Width of one column: the longest rendered string, but never below its
    // default width (the ColWidths member starts out as that default).
    auto col_width = [](const vector<RowFields>& rows, const string RowFields::* field, unsigned int minimum)
    {
        return std::ranges::fold_left(rows | views::transform(field) | views::transform(&string::size), minimum,
                                      [](unsigned int a, size_t b) { return max(a, static_cast<unsigned int>(b)); });
    };

    ColWidths w;
    w.inode = col_width(rows, &RowFields::inode, w.inode);
    w.nlinks = col_width(rows, &RowFields::nlinks, w.nlinks);
    w.owner = col_width(rows, &RowFields::owner, w.owner);
    w.group = col_width(rows, &RowFields::group, w.group);
    w.size = col_width(rows, &RowFields::size, w.size);

    return w;
}

void OutputFormatter::format(const vector<FileAttributes>& files, const Config& config)
{
    // --short: just the names, no columns and no total line
    if (config.short_names)
    {
        for (const auto& file : files)
        {
            println("{}", build_name(file, config, false));
        }
        return;
    }

    // Resolve "now" once for the whole listing; the short date column compares years
    const time_t now = time(nullptr);

    // Pass 1: gather every field as a string, then size the columns from the full dataset
    // (the trailing () on ranges::to is required: libc++'s pipe sugar rejects the bare adaptor)
    auto rows = (files | views::transform([&](const FileAttributes& f) { return build_fields(f, config, now); }))
                | ranges::to<vector<RowFields>>();

    ColWidths w = compute_widths(rows);

    // Header: total size (not shown with -d, which just stats each entry)
    if (!config.show_directory_only)
    {
        const uintmax_t total =
            std::ranges::fold_left(files | views::transform(&FileAttributes::size), uintmax_t{ 0 }, std::plus{});
        println("total {}", detail::human_readable_size(total, config.show_float_size));
    }

    // Pass 2: render each row to a string, then print
    for (const auto& row : rows)
    {
        println("{}", render_line(row, config, w));
    }
}

// Append the entry's name, or its absolute path when `full`, directly to `out` (no temporaries)
static void append_name(string& out, const FileAttributes& file, bool full)
{
    if (full)
        detail::append_full_path(out, file);
    else
        out += file.name;
}

// The displayed name: colored, -F aware, with a / suffix for directories and optionally "-> target"
// for symlinks
string OutputFormatter::build_name(const FileAttributes& file, const Config& config, bool with_link_target)
{
    string name;

    // -F: the directory is appended straight into the row, name follows unless the dir is the entry
    // itself
    const bool full = config.show_full_path && file.dir;

    // Colored name with suffix
    if (config.use_colors)
    {
        name += ColorManager::instance().get_color(file);
        append_name(name, file, full);
        name += ansi::reset;
    }
    else
    {
        append_name(name, file, full);
    }

    // Only add / suffix if name doesn't already end with /
    if (file.is_directory() && !file.name.ends_with('/'))
        name += '/';

    if (with_link_target && file.is_symlink())
    {
        using namespace std::filesystem;
        error_code ec;
        auto target = read_symlink(file.dir ? *file.dir / file.name : path(file.name), ec);
        if (!ec)
            name += " -> " + target.string();
    }

    return name;
}

RowFields OutputFormatter::build_fields(const FileAttributes& file, const Config& config, time_t now)
{
    RowFields f;

    if (config.show_inode)
        f.inode = to_string(file.inode);

    if (config.show_long_format)
    {
        f.perms = detail::permission_string(file.type, file.permissions);
        f.nlinks = to_string(file.nlinks);

        // --no-group hides the group column without touching the owner; -n
        // switches both to numeric ids. Missing names always fall back to ids.
        f.owner = (config.show_numeric_ids || !file.owner_name) ? to_string(file.uid_int()) : *file.owner_name;
        if (config.show_group)
            f.group = (config.show_numeric_ids || !file.group_name) ? to_string(file.gid_int()) : *file.group_name;

        f.size = config.show_human_readable ? detail::human_readable_size(file.size, config.show_float_size)
                                            : to_string(file.size);

        f.date = detail::format_date(file.date(config.date_field), config.show_long_date, now);
    }
    else
    {
        f.size = to_string(file.size);
    }

    f.name = build_name(file, config, true);

    return f;
}

string OutputFormatter::render_line(const RowFields& f, const Config& config, const ColWidths& w)
{
    string line;

    if (config.show_inode)
        line += std::format("{:>{}} ", f.inode, w.inode);

    if (config.show_long_format)
    {
        if (config.show_group)
            line += std::format("{} {:>{}} {:<{}} {:<{}} {:>{}} {} ", f.perms, f.nlinks, w.nlinks, f.owner, w.owner,
                                f.group, w.group, f.size, w.size, f.date);
        else
            line += std::format("{} {:>{}} {:<{}} {:>{}} {} ", f.perms, f.nlinks, w.nlinks, f.owner, w.owner, f.size,
                                w.size, f.date);
    }
    else
        line += std::format("{:>{}} ", f.size, w.size);

    line += f.name;
    return line;
}

void OutputFormatter::print_file(const FileAttributes& file, const Config& config, const ColWidths& w)
{
    println("{}", render_line(build_fields(file, config, time(nullptr)), config, w));
}

void OutputFormatter::print_directory(const string& dir_name, const Config& config)
{
    if (config.show_long_format)
        println("total {}", "0");
    println("{}", dir_name);
    println("/");
}

// Only writes to stderr
void OutputFormatter::print_error(const string& path, const std::string& error) NO_COVERAGE
{
    cerr << "dir: " << path << ": " << error << "\n";
}

} // namespace dir
