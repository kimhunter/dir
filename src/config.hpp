#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Leaves a function out of llvm-cov instrumentation (llvm-cov has no LCOV_EXCL-style comments)
#define NO_COVERAGE __attribute__((no_profile_instrument_function))

namespace dir
{

// File type classification based on mode
enum class FileType : uint8_t
{
    Regular = 0,
    Directory,
    Symlink,
    Socket,
    FIFO,
    BlockDevice,
    CharDevice,
    Unknown
};

// Which timestamp is shown in the date column and used by time sorting
enum class DateField : uint8_t
{
    Modified, // m (default)
    Created,  // c (birth time where the OS provides it, otherwise inode change time)
    Accessed  // a
};

// File permission flags
struct PermissionFlags
{
    bool user_read : 1;
    bool user_write : 1;
    bool user_exec : 1;
    bool group_read : 1;
    bool group_write : 1;
    bool group_exec : 1;
    bool other_read : 1;
    bool other_write : 1;
    bool other_exec : 1;
    bool setuid : 1;
    bool setgid : 1;
    bool sticky : 1;

    static constexpr PermissionFlags none()
    {
        PermissionFlags p{};
        return p;
    }
};

// Extended file attributes
struct FileAttributes
{
    std::string name;
    // Absolute directory this entry lives in, shared by every entry from the same listing.
    // For ".", ".." (and a root "/" given with -d) it is the entry's own path, not its parent.
    // Joining dir and name is left to the formatter.
    std::shared_ptr<const std::filesystem::path> dir;
    FileType type = FileType::Unknown;
    std::uintmax_t size = 0;
    PermissionFlags permissions;
    std::uintmax_t nlinks = 0;
    ino_t inode = 0;
    std::optional<uid_t> uid;
    std::optional<gid_t> gid;
    std::optional<std::time_t> create_time;
    std::optional<std::time_t> access_time;
    std::optional<std::time_t> modify_time;
    std::optional<std::time_t> change_time;
    // Owner/group names, shared by every entry with the same uid/gid (see
    // NameCache in file_scanner.cpp); null when the id is negative or unknown
    std::shared_ptr<const std::string> owner_name;
    std::shared_ptr<const std::string> group_name;

    // The timestamp selected by --date
    std::optional<std::time_t> date(DateField field) const noexcept
    {
        switch (field)
        {
            case DateField::Created:
                return create_time;
            case DateField::Accessed:
                return access_time;
            case DateField::Modified:
            default:
                return modify_time;
        }
    }

    using PermIntID = std::make_signed_t<uid_t>;
    PermIntID uid_int() const
    {
        if (uid)
            return static_cast<PermIntID>(*uid);
        return -1;
    }

    PermIntID gid_int() const
    {
        if (gid)
            return static_cast<PermIntID>(*gid);
        return -1;
    }

    bool is_directory() const noexcept { return type == FileType::Directory; }
    bool is_symlink() const noexcept { return type == FileType::Symlink; }
    bool is_regular() const noexcept { return type == FileType::Regular; }
    // True when any execute bit is set. Directories carry the x bit too (there it
    // means "traversable"), so pair this with is_regular() to mean "executable file"
    bool is_executable() const noexcept
    {
        return permissions.user_exec || permissions.group_exec || permissions.other_exec;
    }
};

// Command line configuration
struct Config
{
    // Display options
    bool show_long_format = true;               // -l (default)
    bool show_all = true;                       // -a (default)
    bool show_dot_entries = true;               // false with -A: hidden files, but no . and ..
    bool show_classified = true;                // -G (default)
    bool show_group = true;                     // -g (default); --no-group hides the column
    bool show_numeric_ids = false;              // -n: numeric owner/group instead of names
    bool show_human_readable = true;            // -h (default)
    bool show_inode = false;                    // -i (off by default)
    bool show_long_date = false;                // --long-date
    bool show_directory_only = false;           // -d
    bool show_total_size = true;                // -s (default)
    bool show_full_path = false;                // -F
    bool show_float_size = false;               // --float (default off, integer sizes)
    bool show_help = false;                     // --help, or a lone -h (no paths, no -d)
    DateField date_field = DateField::Modified; // --date=[c|m|a]

    // Sorting options
    enum class SortOrder
    {
        None,
        Name,
        Size,
        Time,
        Type
    };
    SortOrder sort_order = SortOrder::Name;
    bool reverse_sort = false;

    // Output options
    bool use_colors = true;
    bool short_names = false; // --short: only names, one per line
    bool output_json = false; // --json: pretty-printed JSON instead of text rows

    // Input paths
    std::vector<std::string> paths;

    bool has_paths() const noexcept { return !paths.empty(); }
    bool show_details() const noexcept { return show_long_format; }
};

// Helper functions
namespace detail
{
std::string human_readable_size(uintmax_t size, bool show_float);
// Format a timestamp for the date column. `now` is resolved once per run by
// the caller (the short format compares years against it). Timestamps that
// localtime cannot represent render as "???" instead of crashing.
std::string format_date(const std::optional<std::time_t>& opt_time, bool long_date, std::time_t now);
FileType classify_file(const std::filesystem::file_status& status);
PermissionFlags get_permissions(const std::filesystem::perms& p);
// Map an lstat st_mode to filesystem type/permissions, so a path that was
// already lstat'ed needs no second stat (symlink_status) for its type
std::filesystem::file_type file_type_from_mode(mode_t mode);
std::filesystem::perms permissions_from_mode(mode_t mode);
// ls-style mode string: type char + rwx triplets (with s/S/t/T for setuid/setgid/sticky)
std::string permission_string(FileType type, const PermissionFlags& p);
std::string file_type_char(FileType type);
// Append the entry's absolute path to `out` (dir, then name unless the dir is the entry itself)
void append_full_path(std::string& out, const FileAttributes& file);
} // namespace detail

} // namespace dir
