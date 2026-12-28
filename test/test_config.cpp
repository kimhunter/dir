#include "config.hpp"
#include "test.hpp"
#include <ctime>
#include <sys/stat.h>

using namespace dir;
namespace fs = std::filesystem;
using P = fs::perms;

static std::string mode(FileType type, P p) { return detail::permission_string(type, detail::get_permissions(p)); }

// Usable at compile time, and every flag is clear
static_assert(!PermissionFlags::none().user_read);

TEST(permission_flags_none_has_every_flag_clear)
{
    const auto p = PermissionFlags::none();
    CHECK(!p.user_read);
    CHECK(!p.user_write);
    CHECK(!p.user_exec);
    CHECK(!p.group_read);
    CHECK(!p.group_write);
    CHECK(!p.group_exec);
    CHECK(!p.other_read);
    CHECK(!p.other_write);
    CHECK(!p.other_exec);
    CHECK(!p.setuid);
    CHECK(!p.setgid);
    CHECK(!p.sticky);
}

// none() renders as no permissions at all
TEST(permission_flags_none_renders_as_dashes)
{
    CHECK_EQ(detail::permission_string(FileType::Regular, PermissionFlags::none()), "----------");
}

TEST(human_readable_size_units)
{
    CHECK_EQ(detail::human_readable_size(0, false), "0 B");
    CHECK_EQ(detail::human_readable_size(512, false), "512 B");
    CHECK_EQ(detail::human_readable_size(1024, false), "1 KiB");
    CHECK_EQ(detail::human_readable_size(1536, false), "2 KiB"); // rounds
    CHECK_EQ(detail::human_readable_size(1024ULL * 1024, false), "1 MiB");
    CHECK_EQ(detail::human_readable_size(1024ULL * 1024 * 1024, false), "1 GiB");
}

TEST(human_readable_size_float)
{
    CHECK_EQ(detail::human_readable_size(1536, true), "1.5 KiB");
    CHECK_EQ(detail::human_readable_size(1024, true), "1.0 KiB"); // fixed precision: always one decimal
    CHECK_EQ(detail::human_readable_size(100, true), "100.0 B");
}

TEST(permission_string_regular_file)
{
    CHECK_EQ(mode(FileType::Regular, P::owner_all | P::group_read | P::group_exec | P::others_read | P::others_exec),
             "-rwxr-xr-x");
    CHECK_EQ(mode(FileType::Regular, P::owner_read | P::owner_write | P::group_read | P::others_read), "-rw-r--r--");
    CHECK_EQ(mode(FileType::Regular, P::none), "----------");
}

// Regression: the others-write bit used to be dropped entirely.
TEST(permission_string_other_write)
{
    CHECK_EQ(mode(FileType::Regular, P::all & ~P::others_write), "-rwxrwxr-x");
    CHECK_EQ(mode(FileType::Regular, P::others_write), "--------w-");
}

TEST(permission_string_file_types)
{
    P p = P::owner_all;
    CHECK_EQ(mode(FileType::Directory, p).front(), 'd');
    CHECK_EQ(mode(FileType::Symlink, p).front(), 'l');
    CHECK_EQ(mode(FileType::Socket, p).front(), 's');
    CHECK_EQ(mode(FileType::FIFO, p).front(), 'p');
    CHECK_EQ(mode(FileType::BlockDevice, p).front(), 'b');
    CHECK_EQ(mode(FileType::CharDevice, p).front(), 'c');
    CHECK_EQ(mode(FileType::Unknown, p).front(), '?');
}

TEST(permission_string_special_bits)
{
    P rwxr_xr_x = P::owner_all | P::group_read | P::group_exec | P::others_read | P::others_exec;

    CHECK_EQ(mode(FileType::Regular, rwxr_xr_x | P::set_uid), "-rwsr-xr-x");
    CHECK_EQ(mode(FileType::Regular, rwxr_xr_x | P::set_gid), "-rwxr-sr-x");
    CHECK_EQ(mode(FileType::Directory, P::all | P::sticky_bit), "drwxrwxrwt");

    // Special bit without the execute bit shows uppercase
    CHECK_EQ(mode(FileType::Regular, P::owner_read | P::set_uid), "-r-S------");
    CHECK_EQ(mode(FileType::Directory, (P::all & ~P::others_exec) | P::sticky_bit), "drwxrwxrwT");
}

TEST(file_type_char_values)
{
    CHECK_EQ(detail::file_type_char(FileType::Regular), "-");
    CHECK_EQ(detail::file_type_char(FileType::Directory), "d");
    CHECK_EQ(detail::file_type_char(FileType::Unknown), "?");
}

TEST(file_type_from_mode_covers_every_type)
{
    CHECK_EQ(detail::file_type_from_mode(S_IFREG | 0644), fs::file_type::regular);
    CHECK_EQ(detail::file_type_from_mode(S_IFDIR | 0755), fs::file_type::directory);
    CHECK_EQ(detail::file_type_from_mode(S_IFLNK | 0777), fs::file_type::symlink);
    CHECK_EQ(detail::file_type_from_mode(S_IFSOCK | 0644), fs::file_type::socket);
    CHECK_EQ(detail::file_type_from_mode(S_IFIFO | 0644), fs::file_type::fifo);
    CHECK_EQ(detail::file_type_from_mode(S_IFBLK | 0600), fs::file_type::block);
    CHECK_EQ(detail::file_type_from_mode(S_IFCHR | 0600), fs::file_type::character);
    CHECK_EQ(detail::file_type_from_mode(0), fs::file_type::none);
}

TEST(permissions_from_mode_maps_every_bit)
{
    // 0644: rw-r--r--
    const auto rw_r_r = fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read;
    CHECK_EQ(detail::permissions_from_mode(0644), rw_r_r);

    // 0777 plus the special bits: every rwx bit and setuid/setgid/sticky on
    const auto rwx_all = fs::perms::owner_all | fs::perms::group_all | fs::perms::others_all;
    CHECK_EQ(detail::permissions_from_mode(0777 | S_ISUID | S_ISGID | S_ISVTX),
             rwx_all | fs::perms::set_uid | fs::perms::set_gid | fs::perms::sticky_bit);

    CHECK_EQ(detail::permissions_from_mode(0), fs::perms::none);
}

TEST(format_date_out_of_range_renders_question_marks)
{
    const auto max_t = std::numeric_limits<std::time_t>::max();
    // localtime_r returns nullptr for timestamps it cannot represent; the old
    // *localtime(&t) dereference crashed on these
    CHECK_EQ(detail::format_date(max_t, false, 0), "???");

    // The same check guards the caller-supplied "now"
    std::tm tm{};
    tm.tm_year = 2024 - 1900;
    tm.tm_isdst = -1;
    CHECK_EQ(detail::format_date(std::mktime(&tm), false, max_t), "???");
}

TEST(format_date_missing_and_long)
{
    CHECK_EQ(detail::format_date(std::nullopt, false, 0), "???");

    std::tm tm{};
    tm.tm_year = 2020 - 1900;
    tm.tm_mon = 0;
    tm.tm_mday = 2;
    tm.tm_hour = 3;
    tm.tm_min = 4;
    tm.tm_sec = 5;
    tm.tm_isdst = -1;
    std::time_t t = std::mktime(&tm);
    CHECK_EQ(detail::format_date(t, true, 0), "2020-01-02 03:04:05");
}

TEST(format_date_short_old_year_shows_year)
{
    std::tm tm{};
    tm.tm_year = 2001 - 1900;
    tm.tm_mon = 5;
    tm.tm_mday = 7;
    tm.tm_hour = 12;
    tm.tm_isdst = -1;
    std::time_t t = std::mktime(&tm);

    std::tm now_tm{};
    now_tm.tm_year = 2024 - 1900;
    now_tm.tm_isdst = -1;
    CHECK_EQ(detail::format_date(t, false, std::mktime(&now_tm)), "Jun 07  2001");
}

TEST(default_config_is_ls_lah)
{
    Config c{};
    CHECK(c.show_long_format);
    CHECK(c.show_all);
    CHECK(c.show_human_readable);
    CHECK(!c.show_inode);
    CHECK(c.show_group);
    CHECK(!c.show_numeric_ids);
    CHECK(c.use_colors);
    CHECK(!c.show_directory_only);
    CHECK(!c.show_long_date);
    CHECK(!c.has_paths());
    CHECK_EQ(c.sort_order, Config::SortOrder::Name);
}

TEST(config_show_details_follows_long_format)
{
    Config c{};
    CHECK(c.show_details());
    c.show_long_format = false;
    CHECK(!c.show_details());
}

TEST(human_readable_size_caps_at_pebibytes)
{
    CHECK_EQ(detail::human_readable_size(uintmax_t{ 1 } << 50, false), "1 PiB");
    CHECK_EQ(detail::human_readable_size(uintmax_t{ 1 } << 60, false), "1024 PiB");
}

TEST(format_date_short_this_year_shows_time)
{
    std::tm tm{};
    tm.tm_year = 2024 - 1900;
    tm.tm_mon = 5; // June
    tm.tm_mday = 7;
    tm.tm_hour = 12;
    tm.tm_min = 34;
    tm.tm_isdst = -1;
    const std::time_t file_t = std::mktime(&tm);
    tm.tm_min = 0; // now is the same day, different minute: must not leak into the output
    const std::time_t now = std::mktime(&tm);
    CHECK_EQ(detail::format_date(file_t, false, now), "Jun 07 12:34");
}

TEST(classify_file_covers_every_type)
{
    using ft = fs::file_type;
    CHECK_EQ(detail::classify_file(fs::file_status(ft::regular)), FileType::Regular);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::directory)), FileType::Directory);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::symlink)), FileType::Symlink);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::socket)), FileType::Socket);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::fifo)), FileType::FIFO);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::block)), FileType::BlockDevice);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::character)), FileType::CharDevice);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::none)), FileType::Unknown);
    CHECK_EQ(detail::classify_file(fs::file_status(ft::not_found)), FileType::Unknown);
}

static std::string full_path(const char* dir, const char* name)
{
    FileAttributes f;
    f.name = name;
    if (dir)
        f.dir = std::make_shared<const fs::path>(dir);
    std::string out;
    detail::append_full_path(out, f);
    return out;
}

TEST(append_full_path_cases)
{
    CHECK_EQ(full_path(nullptr, "a.txt"), "a.txt"); // no dir: just the name
    CHECK_EQ(full_path("/tmp/x", "a.txt"), "/tmp/x/a.txt");
    CHECK_EQ(full_path("/", "a.txt"), "/a.txt");  // no doubled slash under the root
    CHECK_EQ(full_path("/tmp/x", "."), "/tmp/x"); // . .. and / are the dir itself
    CHECK_EQ(full_path("/tmp", ".."), "/tmp");
    CHECK_EQ(full_path("/", "/"), "/");
}

// An unknown DateField falls back to the modified time
TEST(file_attributes_date_defaults_to_modified)
{
    FileAttributes f;
    f.modify_time = std::time_t{ 1 };
    f.create_time = std::time_t{ 2 };
    f.access_time = std::time_t{ 3 };
    CHECK_EQ(f.date(DateField::Modified), f.modify_time);
    CHECK_EQ(f.date(DateField::Created), f.create_time);
    CHECK_EQ(f.date(DateField::Accessed), f.access_time);
    CHECK_EQ(f.date(static_cast<DateField>(99)), f.modify_time);
}

// uid_int/gid_int report -1 when the id is unavailable, else the id itself
TEST(file_attributes_uid_gid_int_fallback)
{
    FileAttributes f;
    CHECK(!f.uid.has_value());
    CHECK(!f.gid.has_value());
    CHECK_EQ(f.uid_int(), FileAttributes::PermIntID{ -1 });
    CHECK_EQ(f.gid_int(), FileAttributes::PermIntID{ -1 });

    f.uid = 501;
    f.gid = 20;
    CHECK_EQ(f.uid_int(), FileAttributes::PermIntID{ 501 });
    CHECK_EQ(f.gid_int(), FileAttributes::PermIntID{ 20 });
}
