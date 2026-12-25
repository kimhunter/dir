#include "config.hpp"
#include <ctime>
#include <format>
#include <sstream>

using namespace std;

namespace dir
{

Config Config::default_config()
{
    Config c;
    c.show_long_format = true;
    c.show_all = true;
    c.show_classified = true;
    c.show_group = true;
    c.show_human_readable = true;
    c.show_inode = false;
    c.show_long_date = false;
    c.show_directory_only = false;
    c.show_total_size = true;
    c.sort_order = SortOrder::Name;
    c.reverse_sort = false;
    c.use_colors = true;
    return c;
}

namespace detail
{

// Formats a byte count with binary (IEC) units: each step up is a factor of 1024, not 1000.
//   KiB = kibibyte = 1024 B      MiB = mebibyte = 1024 KiB     GiB = gibibyte = 1024 MiB
//   TiB = tebibyte = 1024 GiB    PiB = pebibyte = 1024 TiB (the largest unit; bigger sizes stay in PiB)
// The decimal (SI) units kB/MB/GB step by 1000, so 1 MB = 1,000,000 B but 1 MiB = 1,048,576 B.
// Integer output rounds to the nearest whole unit; `show_float` keeps the fraction.
std::string human_readable_size(uintmax_t size, bool show_float)
{
    static const vector<string_view> units{ "B", "KiB", "MiB", "GiB", "TiB", "PiB" };

    size_t unit_index = 0;
    double size_d = static_cast<double>(size);

    while (size_d >= 1024.0 && unit_index < 5)
    {
        size_d /= 1024.0;
        ++unit_index;
    }

    ostringstream oss;
    if (show_float)
    {
        // Show floating point: e.g., "1.91797 KiB"
        oss << size_d << " " << units[unit_index];
    }
    else
    {
        // Show integer: e.g., "180 KiB" (round up, always at least 1)
        oss << static_cast<int>(size_d + 0.5f) << " " << units[unit_index];
    }
    return oss.str();
}

std::string format_date(const optional<time_t> &opt_time, bool long_date)
{
    if (!opt_time.has_value())
    {
        return "???";
    }

    time_t t = opt_time.value();
    tm tm_info = *localtime(&t); // copy: localtime() returns a shared static buffer

    if (long_date)
    {
        ostringstream oss;
        oss << put_time(&tm_info, "%Y-%m-%d %H:%M:%S");
        return oss.str();
    }
    else
    {
        // Show month-day-time or month-day-year
        time_t now_time = time(nullptr);
        tm now_info = *localtime(&now_time);

        // If file is from this year, show time, otherwise show date
        if (tm_info.tm_year == now_info.tm_year)
        {
            ostringstream oss;
            oss << put_time(&tm_info, "%b %d %H:%M");
            return oss.str();
        }
        else
        {
            ostringstream oss;
            oss << put_time(&tm_info, "%b %d  %Y");
            return oss.str();
        }
    }
}

FileType classify_file(const filesystem::file_status &status)
{
    switch (status.type())
    {
        case filesystem::file_type::regular:
            return FileType::Regular;
        case filesystem::file_type::directory:
            return FileType::Directory;
        case filesystem::file_type::symlink:
            return FileType::Symlink;
        case filesystem::file_type::socket:
            return FileType::Socket;
        case filesystem::file_type::fifo:
            return FileType::FIFO;
        case filesystem::file_type::block:
            return FileType::BlockDevice;
        case filesystem::file_type::character:
            return FileType::CharDevice;
        default:
            return FileType::Unknown;
    }
}

PermissionFlags get_permissions(const filesystem::perms &p)
{
    PermissionFlags flags{};

    flags.user_read = (p & filesystem::perms::owner_read) != filesystem::perms::none;
    flags.user_write = (p & filesystem::perms::owner_write) != filesystem::perms::none;
    flags.user_exec = (p & filesystem::perms::owner_exec) != filesystem::perms::none;
    flags.group_read = (p & filesystem::perms::group_read) != filesystem::perms::none;
    flags.group_write = (p & filesystem::perms::group_write) != filesystem::perms::none;
    flags.group_exec = (p & filesystem::perms::group_exec) != filesystem::perms::none;
    flags.other_read = (p & filesystem::perms::others_read) != filesystem::perms::none;
    flags.other_write = (p & filesystem::perms::others_write) != filesystem::perms::none;
    flags.other_exec = (p & filesystem::perms::others_exec) != filesystem::perms::none;
    flags.setuid = (p & filesystem::perms::set_uid) != filesystem::perms::none;
    flags.setgid = (p & filesystem::perms::set_gid) != filesystem::perms::none;
    flags.sticky = (p & filesystem::perms::sticky_bit) != filesystem::perms::none;

    return flags;
}

string permission_string(FileType type, const PermissionFlags &p)
{
    // Execute slot: x/- normally; s/S (setuid, setgid) or t/T (sticky) when the special bit is set.
    // Lowercase means the execute bit is also set.
    auto exec_char = [](bool exec, bool special, char on)
    { return special ? (exec ? on : static_cast<char>(on - 32)) : (exec ? 'x' : '-'); };

    string result;
    result.reserve(10);

    result += file_type_char(type);
    result += p.user_read ? 'r' : '-';
    result += p.user_write ? 'w' : '-';
    result += exec_char(p.user_exec, p.setuid, 's');
    result += p.group_read ? 'r' : '-';
    result += p.group_write ? 'w' : '-';
    result += exec_char(p.group_exec, p.setgid, 's');
    result += p.other_read ? 'r' : '-';
    result += p.other_write ? 'w' : '-';
    result += exec_char(p.other_exec, p.sticky, 't');

    return result;
}

string file_type_char(FileType type)
{
    switch (type)
    {
        case FileType::Regular:
            return "-";
        case FileType::Directory:
            return "d";
        case FileType::Symlink:
            return "l";
        case FileType::Socket:
            return "s";
        case FileType::FIFO:
            return "p";
        case FileType::BlockDevice:
            return "b";
        case FileType::CharDevice:
            return "c";
        default:
            return "?";
    }
}

void append_full_path(string &out, const FileAttributes &file)
{
    if (!file.dir)
    {
        out += file.name;
        return;
    }
    const string &d = file.dir->native();
    out += d;
    if (file.name == "." || file.name == ".." || file.name == "/")
        return;
    if (!d.ends_with('/'))
        out += '/';
    out += file.name;
}

} // namespace detail

} // namespace dir
