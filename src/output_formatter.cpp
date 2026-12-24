#include "output_formatter.hpp"
#include <algorithm>
#include <format>
#include <iostream>
#include <print>
#include <string>
#include <vector>

using namespace std;

namespace dir
{

ColorManager &ColorManager::instance()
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

string_view ColorManager::get_color(const FileAttributes &file) const { return get_color(file.type); }

string_view ColorManager::get_color(const string &name) const
{
    if (name.ends_with('/'))
    {
        return ansi::cyan;
    }

    auto ext_pos = name.rfind('.');
    if (ext_pos != string::npos)
    {
        string ext = name.substr(ext_pos + 1);
        if (ext == "sh" || ext == "bash" || ext == "zsh" || ext == "c" || ext == "cpp" || ext == "h" || ext == "o" ||
            ext == "a" || ext == "bin" || ext == "exe")
        {
            return ansi::green;
        }
    }

    return ansi::white;
}

// Compute dynamic column widths from actual file data (first pass)
ColWidths OutputFormatter::compute_widths(const vector<FileAttributes> &files, const Config &config)
{
    ColWidths w;

    for (const auto &file : files)
    {
        // Inode: right-aligned width needed for largest inode in this listing
        if (config.show_inode)
        {
            string inode_str = to_string(file.inode);
            w.inode = max(w.inode, static_cast<unsigned int>(inode_str.size()));
        }

        // Nlinks
        string nlinks_str = to_string(file.nlinks);
        w.nlinks = max(w.nlinks, static_cast<unsigned int>(nlinks_str.size()));

        // Owner: from owner_name or uid
        if (config.show_group && file.owner_name.has_value())
        {
            w.owner = max(w.owner, static_cast<unsigned int>(file.owner_name->size()));
        }
        else
        {
            string uid_str = to_string(file.uid);
            w.owner = max(w.owner, static_cast<unsigned int>(uid_str.size()));
        }

        // Group: from group_name or gid
        if (config.show_group && file.group_name.has_value())
        {
            w.group = max(w.group, static_cast<unsigned int>(file.group_name->size()));
        }
        else
        {
            string gid_str = to_string(file.gid);
            w.group = max(w.group, static_cast<unsigned int>(gid_str.size()));
        }

        // Size: human-readable string length
        if (config.show_human_readable)
        {
            string hr_size = detail::human_readable_size(file.size, config.show_float_size);
            w.size = max(w.size, static_cast<unsigned int>(hr_size.size()));
        }
    }

    return w;
}

void OutputFormatter::format(const vector<FileAttributes> &files, const Config &config)
{
    // Pass 1: gather every field as a string, then size the columns from the full dataset
    vector<RowFields> rows;
    rows.reserve(files.size());
    for (const auto &file : files)
    {
        rows.push_back(build_fields(file, config));
    }
    ColWidths w = compute_widths(files, config);

    // Header: total size (not shown with -d, which just stats each entry)
    if (!config.show_directory_only)
    {
        uintmax_t total = 0;
        for (const auto &file : files)
        {
            total += file.size;
        }
        println("total {}", detail::human_readable_size(total, config.show_float_size));
    }

    // Pass 2: render each row to a string, then print
    for (const auto &row : rows)
    {
        println("{}", render_line(row, config, w));
    }
}

RowFields OutputFormatter::build_fields(const FileAttributes &file, const Config &config)
{
    RowFields f;

    if (config.show_inode)
    {
        f.inode = to_string(file.inode);
    }

    if (config.show_long_format)
    {
        f.perms = detail::permission_string(file.permissions);
        f.nlinks = to_string(file.nlinks);

        f.owner = (config.show_group && file.owner_name.has_value()) ? *file.owner_name : to_string(file.uid);
        f.group = (config.show_group && file.group_name.has_value()) ? *file.group_name : to_string(file.gid);

        f.size = config.show_human_readable ? detail::human_readable_size(file.size, config.show_float_size)
                                            : to_string(file.size);

        f.date = file.modify_time.has_value() ? detail::format_date(file.modify_time, config.show_long_date) : "???";
    }
    else
    {
        f.size = to_string(file.size);
    }

    // Colored name with suffix
    if (config.use_colors)
    {
        f.name += ColorManager::instance().get_color(file);
        f.name += file.name;
        f.name += ansi::reset;
    }
    else
    {
        f.name = file.name;
    }

    // Only add / suffix if name doesn't already end with /
    if (file.is_directory() && !file.name.ends_with('/'))
    {
        f.name += '/';
    }

    if (file.is_symlink())
    {
        error_code ec;
        auto target = std::filesystem::read_symlink(file.name, ec);
        if (!ec)
        {
            f.name += " -> " + target.string();
        }
    }

    return f;
}

string OutputFormatter::render_line(const RowFields &f, const Config &config, const ColWidths &w)
{
    string line;

    if (config.show_inode)
    {
        line += std::format("{:>{}} ", f.inode, w.inode);
    }

    if (config.show_long_format)
    {
        line += std::format("{}{:>{}} {:<{}} {:<{}} {:>{}} {} ", f.perms, f.nlinks, w.nlinks, f.owner, w.owner, f.group,
                            w.group, f.size, w.size, f.date);
    }
    else
    {
        line += std::format("{:>{}} ", f.size, w.size);
    }

    line += f.name;
    return line;
}

void OutputFormatter::print_file(const FileAttributes &file, const Config &config, const ColWidths &w)
{
    println("{}", render_line(build_fields(file, config), config, w));
}

void OutputFormatter::print_directory(const string &dir_name, const Config &config)
{
    if (config.show_long_format)
    {
        println("total {}", "0");
    }
    println("{}", dir_name);
    println("/");
}

void OutputFormatter::print_error(const string &path, const std::string &error)
{
    cerr << "dir: " << path << ": " << error << "\n";
}

} // namespace dir
