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

void OutputFormatter::format(const vector<FileAttributes> &files, const Config &config)
{
    // -d: just show stat info for each entry without enumerating contents
    if (config.show_directory_only)
    {
        for (const auto &file : files)
        {
            print_file(file, config);
        }
        return;
    }

    // Default: total size header followed by individual entries
    uintmax_t total = 0;
    for (const auto &file : files)
    {
        total += file.size;
    }

    println("total {}", detail::human_readable_size(total, config.show_float_size));

    for (const auto &file : files)
    {
        print_file(file, config);
    }
}

void OutputFormatter::print_file(const FileAttributes &file, const Config &config)
{
    // Inode column - use wide enough field for 64-bit filesystems
    if (config.show_inode)
    {
        print("{:>20} ", file.inode);
    }

    // Long format
    if (config.show_long_format)
    {
        print("{}", detail::permission_string(file.permissions));
        print(" {:>3}", file.nlinks);

        if (config.show_group && file.owner_name)
        {
            print(" {:<10}", file.owner_name.value());
        }
        else
        {
            print(" {:<10}", file.uid);
        }

        if (config.show_group && file.group_name)
        {
            print(" {:<10}", file.group_name.value());
        }
        else
        {
            print(" {:<10}", file.gid);
        }

        // Size column - human readable with fixed width for alignment
        if (config.show_human_readable)
        {
            string hr_size = detail::human_readable_size(file.size, config.show_float_size);
            int pad = 10 - static_cast<int>(hr_size.size());
            if (pad < 0)
                pad = 0;
            for (int i = 0; i < pad; ++i)
                print(" ");
            print("{} ", hr_size);
        }
        else
        {
            print("{:>12} ", file.size);
        }

        // Date column
        if (file.modify_time.has_value())
        {
            string date_str = detail::format_date(file.modify_time, config.show_long_date);
            print(" {} ", date_str); // trailing space before filename
        }
        else
        {
            print(" ??? ");
        }
    }
    else
    {
        print("{:>10} ", file.size);
    }

    // Build colored name with suffix
    string colored_name;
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

    if (file.is_directory())
    {
        colored_name += "/";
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

void OutputFormatter::print_error(const string &path, const string &error)
{
    cerr << "dir: " << path << ": " << error << "\n";
}

} // namespace dir
