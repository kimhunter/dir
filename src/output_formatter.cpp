#include "output_formatter.hpp"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <format>

using namespace std;

namespace dir {

ColorManager& ColorManager::instance() {
    static ColorManager inst;
    return inst;
}

string_view ColorManager::get_color(FileType type) const {
    switch (type) {
        case FileType::Directory: return ansi::cyan;
        case FileType::Symlink: return ansi::magenta;
        case FileType::Socket: return ansi::magenta;
        case FileType::FIFO: return ansi::magenta;
        case FileType::BlockDevice: return ansi::cyan;
        case FileType::CharDevice: return ansi::cyan;
        case FileType::Regular:
        default:
            // Check if executable
            return ansi::white;
    }
}

string_view ColorManager::get_color(const FileAttributes& file) const {
    return get_color(file.type);
}

string_view ColorManager::get_color(const string& name) const {
    // Check if directory
    if (name.ends_with('/')) {
        return ansi::cyan;
    }

    // Check if executable
    auto ext_pos = name.rfind('.');
    if (ext_pos != string::npos) {
        string_view ext = name.substr(ext_pos + 1);
        if (ext == "sh" || ext == "bash" || ext == "zsh" || ext == "c" ||
            ext == "cpp" || ext == "h" || ext == "o" || ext == "a" ||
            ext == "bin" || ext == "exe") {
            return ansi::green;
        }
    }

    return ansi::white;
}

void OutputFormatter::format(const vector<FileAttributes>& files, const Config& config) {
    if (!config.show_total_size || config.show_directory_only) {
        for (const auto& file : files) {
            print_file(file, config);
        }
        return;
    }

    // Calculate total size
    uintmax_t total = 0;
    for (const auto& file : files) {
        total += file.size;
    }

    cout << "total " << detail::human_readable_size(total) << "\n";

    for (const auto& file : files) {
        print_file(file, config);
    }
}

void OutputFormatter::print_file(const FileAttributes& file, const Config& config) {
    ostringstream line;

    if (config.show_inode) {
        line << format("{:>10} ", file.inode);
    }

    if (config.show_long_format) {
        line << detail::permission_string(file.permissions);
        line << format(" {:>3}", file.nlinks);

        if (config.show_group && file.owner_name) {
            line << format(" {:<10}", file.owner_name.value());
        } else {
            line << format(" {:<10}", file.uid);
        }

        if (config.show_group && file.group_name) {
            line << format(" {:<10}", file.group_name.value());
        } else {
            line << format(" {:<10}", file.gid);
        }

        if (config.show_human_readable) {
            line << format(" {:>10} ", detail::human_readable_size(file.size));
        } else {
            line << format(" {:>10} ", file.size);
        }

        if (file.modify_time.has_value()) {
            line << format(" {} ", detail::format_date(file.modify_time, config.show_long_date));
        } else {
            line << "         ";
        }
    } else {
        line << format(" {:>10} ", file.size);
    }

    // Add color prefix if needed
    string colored_name;
    if (config.use_colors) {
        auto color = ColorManager::instance().get_color(file);
        colored_name += format("{}{}", color, file.name);
        colored_name += ansi::reset;
    } else {
        colored_name = file.name;
    }

    // Add trailing slash for directories
    if (file.is_directory()) {
        colored_name += "/";
    }

    // Add symlink info
    if (file.is_symlink()) {
        // Try to read symlink target
        error_code ec;
        auto target = read_symlink(file.name, ec);
        if (!ec) {
            colored_name += " -> " + target.string();
        }
    }

    line << colored_name;

    cout << line.str() << "\n";
}

void OutputFormatter::print_directory(const string& dir_name, const Config& config) {
    if (config.show_long_format) {
        cout << "total " << "0\n";
    }
    cout << dir_name << "/\n";
}

void OutputFormatter::print_error(const string& path, const string& error) {
    cerr << "dir: " << path << ": " << error << "\n";
}

} // namespace dir
