#include "config.hpp"
#include <ctime>
#include <format>
#include <sstream>
#include <sys/stat.h>

using namespace std;

namespace dir
{

namespace detail
{

// Formats a byte count with binary (IEC) units: each step up is a factor of 1024, not 1000.
//   KiB = kibibyte = 1024 B      MiB = mebibyte = 1024 KiB     GiB = gibibyte = 1024 MiB
//   TiB = tebibyte = 1024 GiB    PiB = pebibyte = 1024 TiB (the largest unit; bigger sizes stay in
//   PiB)
// The decimal (SI) units kB/MB/GB step by 1000, so 1 MB = 1,000,000 B but 1 MiB = 1,048,576 B.
// Integer output rounds to the nearest whole unit; `show_float` keeps the fraction.
std::string human_readable_size(uintmax_t size, bool show_float)
{
    static const vector<string_view> units{ "B", "KiB", "MiB", "GiB", "TiB", "PiB" };

    size_t unit_index = 0;
    const auto kMaxIndex = units.size() - 1;
    double size_d = static_cast<double>(size);
    constexpr auto kByteStep = 1024.0;

    while (size_d >= kByteStep && unit_index < kMaxIndex)
    {
        size_d /= kByteStep;
        ++unit_index;
    }

    ostringstream oss;
    if (show_float)
    {
        // Show floating point with fixed precision (one decimal): e.g., "1.5 KiB", "1.0 KiB"
        oss << std::format("{:.1f}", size_d) << " " << units[unit_index];
    }
    else
    {
        // Show integer: e.g., "180 KiB" (rounds to nearest)
        oss << static_cast<int>(size_d + 0.5f) << " " << units[unit_index];
    }
    return oss.str();
}

std::string format_date(const optional<time_t>& opt_time, bool long_date, time_t now)
{
    if (!opt_time.has_value())
        return "???";

    const time_t t = opt_time.value();
    tm tm_info{};
    if (localtime_r(&t, &tm_info) == nullptr) // unrepresentable timestamp: render, don't crash
        return "???";

    if (long_date)
    {
        ostringstream oss;
        oss << put_time(&tm_info, "%Y-%m-%d %H:%M:%S");
        return oss.str();
    }
    else
    {
        // Show month-day-time or month-day-year
        tm now_info{};
        if (localtime_r(&now, &now_info) == nullptr)
            return "???";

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

FileType classify_file(const filesystem::file_status& status)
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

PermissionFlags get_permissions(const filesystem::perms& p)
{
    using namespace filesystem;
    constexpr auto none = perms::none;
    return PermissionFlags{
        .user_read = (p & perms::owner_read) != none,
        .user_write = (p & perms::owner_write) != none,
        .user_exec = (p & perms::owner_exec) != none,
        .group_read = (p & perms::group_read) != none,
        .group_write = (p & perms::group_write) != none,
        .group_exec = (p & perms::group_exec) != none,
        .other_read = (p & perms::others_read) != none,
        .other_write = (p & perms::others_write) != none,
        .other_exec = (p & perms::others_exec) != none,
        .setuid = (p & perms::set_uid) != none,
        .setgid = (p & perms::set_gid) != none,
        .sticky = (p & perms::sticky_bit) != none,
    };
}

filesystem::file_type file_type_from_mode(mode_t mode)
{
    if (S_ISREG(mode))
        return filesystem::file_type::regular;
    if (S_ISDIR(mode))
        return filesystem::file_type::directory;
    if (S_ISLNK(mode))
        return filesystem::file_type::symlink;
    if (S_ISSOCK(mode))
        return filesystem::file_type::socket;
    if (S_ISFIFO(mode))
        return filesystem::file_type::fifo;
    if (S_ISBLK(mode))
        return filesystem::file_type::block;
    if (S_ISCHR(mode))
        return filesystem::file_type::character;
    return filesystem::file_type::none;
}

filesystem::perms permissions_from_mode(mode_t mode)
{
    using p = filesystem::perms;
    p out = p::none;
    if ((mode & S_IRUSR) != 0)
        out |= p::owner_read;
    if ((mode & S_IWUSR) != 0)
        out |= p::owner_write;
    if ((mode & S_IXUSR) != 0)
        out |= p::owner_exec;
    if ((mode & S_IRGRP) != 0)
        out |= p::group_read;
    if ((mode & S_IWGRP) != 0)
        out |= p::group_write;
    if ((mode & S_IXGRP) != 0)
        out |= p::group_exec;
    if ((mode & S_IROTH) != 0)
        out |= p::others_read;
    if ((mode & S_IWOTH) != 0)
        out |= p::others_write;
    if ((mode & S_IXOTH) != 0)
        out |= p::others_exec;
    if ((mode & S_ISUID) != 0)
        out |= p::set_uid;
    if ((mode & S_ISGID) != 0)
        out |= p::set_gid;
    if ((mode & S_ISVTX) != 0)
        out |= p::sticky_bit;
    return out;
}

string permission_string(FileType type, const PermissionFlags& p)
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

void append_full_path(string& out, const FileAttributes& file)
{
    if (!file.dir)
    {
        out += file.name;
        return;
    }
    const string& d = file.dir->native();
    out += d;
    if (file.name == "." || file.name == ".." || file.name == "/")
        return;
    if (!d.ends_with('/'))
        out += '/';
    out += file.name;
}

} // namespace detail

} // namespace dir
