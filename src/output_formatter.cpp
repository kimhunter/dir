#include "output_formatter.hpp"
#include <algorithm>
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
    // -d: just show stat info for each entry without enumerating contents
    if (config.show_directory_only)
    {
        ColWidths w = compute_widths(files, config);
        for (const auto &file : files)
        {
            print_file(file, config, w);
        }
        return;
    }
    ColWidths w = compute_widths(files, config);

    // Total size header
    uintmax_t total = 0;
    for (const auto &file : files)
    {
        total += file.size;
    }
    println("total {}", detail::human_readable_size(total, config.show_float_size));

    // Second pass: print each file with computed dynamic widths
    for (const auto &file : files)
    {
        print_file(file, config, w);
    }
}

void OutputFormatter::print_file(const FileAttributes &file, const Config &config, const ColWidths &w)
{
    // Inode column - right-aligned to dynamic width
    if (config.show_inode)
    {
        string inode_str = to_string(file.inode);
        int pad = static_cast<int>(w.inode) - static_cast<int>(inode_str.size());
        for (int i = 0; i < pad && pad >= 0; ++i)
            print(" ");
        print("{} ", inode_str);
    }

    // Long format
    if (config.show_long_format)
    {
        print("{}", detail::permission_string(file.permissions));

        // Nlinks column - right-aligned to dynamic width
        string nlinks_str = to_string(file.nlinks);
        int pad = static_cast<int>(w.nlinks) - static_cast<int>(nlinks_str.size());
        for (int i = 0; i < pad && pad >= 0; ++i)
            print(" ");
        print("{} ", nlinks_str);

        // Owner column - left-aligned to dynamic width, padded right with space
        string owner_str;
        if (config.show_group && file.owner_name.has_value())
        {
            owner_str = *file.owner_name;
        }
        else
        {
            owner_str = to_string(file.uid);
        }
        print("{} ", owner_str);

        // Group column - left-aligned to dynamic width, padded right with space
        string group_str;
        if (config.show_group && file.group_name.has_value())
        {
            group_str = *file.group_name;
        }
        else
        {
            group_str = to_string(file.gid);
        }
        print("{} ", group_str);

        // Size column - right-aligned to dynamic width
        if (config.show_human_readable)
        {
            string size_str = detail::human_readable_size(file.size, config.show_float_size);
            int pad = static_cast<int>(w.size) - static_cast<int>(size_str.size());
            for (int i = 0; i < pad && pad >= 0; ++i)
                print(" ");
            print("{} ", size_str);
        }
        else
        {
            string size_str = to_string(file.size);
            int pad = static_cast<int>(w.size) - static_cast<int>(size_str.size());
            for (int i = 0; i < pad && pad >= 0; ++i)
                print(" ");
            print("{} ", size_str);
        }

        // Date column
        if (file.modify_time.has_value())
        {
            string date_str = detail::format_date(file.modify_time, config.show_long_date);
            print("{}", date_str);
        }
        else
        {
            print("???");
        }
    }
    else
    {
        // Non-long format: just size column
        string size_str = to_string(file.size);
        int pad = static_cast<int>(w.size) - static_cast<int>(size_str.size());
        for (int i = 0; i < pad && pad >= 0; ++i)
            print(" ");
        print("{} ", size_str);
    }

    // Build colored name with suffix
    string colored_name;
    bool already_ends_slash = file.name.ends_with('/');
    if (config.use_colors)
    {
        auto color = ColorManager::instance().get_color(file);
        colored_name += color;
        colored_name += file.name;
        colored_name += ansi::reset;
    }
    else
    {
        colored_name = file.name;
    }

    // Only add / suffix if name doesn't already end with /
    if (file.is_directory() && !already_ends_slash)
    {
        colored_name += '/';
    }

    if (file.is_symlink())
    {
        error_code ec;
        auto target = std::filesystem::read_symlink(file.name, ec);
        if (!ec)
        {
            colored_name += " -> " + target.string();
        }
    }

    // Print with space before filename for consistent alignment
    println(" {}", colored_name);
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
