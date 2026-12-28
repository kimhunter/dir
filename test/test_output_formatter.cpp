#include "output_formatter.hpp"
#include "test.hpp"
#include <ctime>
#include <sstream>

using namespace dir;
namespace fs = std::filesystem;

static std::time_t fixed_time()
{
    std::tm tm{};
    tm.tm_year = 2020 - 1900;
    tm.tm_mon = 0;
    tm.tm_mday = 2;
    tm.tm_hour = 3;
    tm.tm_min = 4;
    tm.tm_sec = 5;
    tm.tm_isdst = -1;
    return std::mktime(&tm);
}

// Fully synthetic entry: no filesystem access needed.
static FileAttributes make_file(std::string name, uintmax_t size, uintmax_t inode, uintmax_t nlinks, const char* owner,
                                const char* group, FileType type = FileType::Regular)
{
    FileAttributes f;
    f.name = std::move(name);
    f.type = type;
    f.size = size;
    f.inode = inode;
    f.nlinks = nlinks;
    f.uid = 501;
    f.gid = 20;
    f.owner_name = std::make_shared<const std::string>(owner);
    f.group_name = std::make_shared<const std::string>(group);
    f.permissions = detail::get_permissions(fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read
                                            | fs::perms::others_read);
    f.modify_time = fixed_time();
    return f;
}

static Config plain_config()
{
    Config c{};
    c.use_colors = false;
    c.show_inode = true;     // most tests exercise the inode column
    c.show_long_date = true; // fixed-width, locale-independent date
    return c;
}

static std::vector<std::string> run_format(const std::vector<FileAttributes>& files, const Config& config)
{
    test::CaptureStdout capture;
    OutputFormatter{}.format(files, config);
    std::istringstream in(capture.finish());

    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);)
    {
        lines.push_back(line);
    }
    return lines;
}

TEST(formatter_single_row_exact_output)
{
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, plain_config());

    CHECK_EQ(lines.size(), size_t{ 2 });
    CHECK_EQ(lines.at(0), "total 10 B");
    //                   inode  perms       nl owner  group  size    date                name
    CHECK_EQ(lines.at(1), " 5 -rw-r--r-- 1 kim  staff 10 B 2020-01-02 03:04:05 a");
}

// Regression: no separator between permissions and the link count
TEST(formatter_space_between_permissions_and_nlinks)
{
    auto lines = run_format({ make_file("a", 1, 5, 23, "kim", "staff") }, plain_config());
    CHECK_EQ(lines.size(), size_t{ 2 });
    CHECK(lines.at(1).find("-rw-r--r-- 23 ") != std::string::npos);
}

// Every column must line up regardless of how wide each field is
TEST(formatter_columns_align_with_mixed_widths)
{
    std::vector<FileAttributes> files = {
        make_file("a", 10, 5, 1, "kim", "staff"),
        make_file("longname", 5ULL * 1024 * 1024, 1152921500312607500ULL, 123, "averyveryverylongowner", "wheel"),
        make_file("d", 4096, 123456, 12, "root", "admin", FileType::Directory),
    };
    auto lines = run_format(files, plain_config());

    CHECK_EQ(lines.size(), size_t{ 4 }); // total + 3 rows
    // Names are uncolored and are the last field, so the name starts at the same offset on every
    // row.
    CHECK_EQ(lines.at(1).size() - std::string("a").size(), lines.at(2).size() - std::string("longname").size());
    CHECK_EQ(lines.at(1).size() - std::string("a").size(), lines.at(3).size() - std::string("d/").size());
}

TEST(formatter_directories_get_slash_suffix)
{
    auto lines = run_format({ make_file("sub", 0, 1, 2, "kim", "staff", FileType::Directory) }, plain_config());
    CHECK(lines.at(1).ends_with(" sub/"));
    CHECK(lines.at(1).find("-rw-r--r--") == std::string::npos); // type char 'd' is present
    CHECK(lines.at(1).find(" drw-r--r-- ") != std::string::npos);
}

TEST(formatter_no_group_hides_the_group_column)
{
    Config c = plain_config();
    c.show_group = false;
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, c);

    CHECK_EQ(lines.size(), size_t{ 2 });
    // The group column is gone entirely; the owner is still shown by name
    CHECK_EQ(lines.at(1), " 5 -rw-r--r-- 1 kim  10 B 2020-01-02 03:04:05 a");
}

TEST(formatter_numeric_ids_show_numbers)
{
    Config c = plain_config();
    c.show_numeric_ids = true;
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, c);

    CHECK_EQ(lines.size(), size_t{ 2 });
    CHECK_EQ(lines.at(1), " 5 -rw-r--r-- 1 501  20   10 B 2020-01-02 03:04:05 a");
}

// Width must come from the displayed string (name), not the numeric id
TEST(formatter_width_follows_displayed_owner)
{
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, plain_config());
    // uid is 501 but "kim" is shown: column is padded to 4, not 3 wide uid or anything larger
    CHECK(lines.at(1).find(" kim  staff ") != std::string::npos);
}

TEST(formatter_directory_only_has_no_total_line)
{
    Config c = plain_config();
    c.show_directory_only = true;
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, c);

    CHECK_EQ(lines.size(), size_t{ 1 });
    CHECK(lines.at(0).find("total") == std::string::npos);
}

TEST(formatter_colors_wrap_name)
{
    Config c = plain_config();
    c.use_colors = true;
    auto lines = run_format({ make_file("sub", 0, 1, 2, "kim", "staff", FileType::Directory) }, c);

    CHECK(lines.at(1).find("\033[") != std::string::npos);
    CHECK(lines.at(1).find("sub") != std::string::npos);
}

// End to end: with colors on, regular files are classified by extension
// (show_classified defaults to true); directories keep their type color
TEST(formatter_classified_colors_regular_files)
{
    Config c = plain_config();
    c.use_colors = true;
    auto lines =
        run_format({ make_file("tool.sh", 0, 1, 1, "kim", "staff"), make_file("notes.txt", 0, 1, 1, "kim", "staff"),
                     make_file("build.sh", 0, 1, 2, "kim", "staff", FileType::Directory) },
                   c);

    const std::string green_script = std::string(ansi::green) + "tool.sh" + std::string(ansi::reset);
    const std::string white_notes = std::string(ansi::white) + "notes.txt" + std::string(ansi::reset);
    // The / suffix on directories follows the reset
    const std::string cyan_dir = std::string(ansi::cyan) + "build.sh" + std::string(ansi::reset) + "/";

    CHECK(lines.at(1).ends_with(green_script));
    CHECK(lines.at(2).ends_with(white_notes));
    CHECK(lines.at(3).ends_with(cyan_dir));
}

// show_classified = false: regular files keep the plain type color even with known extensions
TEST(formatter_unclassified_regular_files_stay_white)
{
    Config c = plain_config();
    c.use_colors = true;
    c.show_classified = false;
    auto lines = run_format({ make_file("tool.sh", 0, 1, 1, "kim", "staff") }, c);

    const std::string white_script = std::string(ansi::white) + "tool.sh" + std::string(ansi::reset);
    CHECK(lines.at(1).ends_with(white_script));
}

// End to end: executable regular files render red; non-executables are unaffected
TEST(formatter_executable_files_are_red)
{
    Config c = plain_config();
    c.use_colors = true;

    auto exe = make_file("tool", 0, 1, 1, "kim", "staff");
    exe.permissions.user_exec = true;
    auto lines = run_format({ exe, make_file("notes.txt", 0, 1, 1, "kim", "staff") }, c);

    const std::string red_tool = std::string(ansi::red) + "tool" + std::string(ansi::reset);
    const std::string white_notes = std::string(ansi::white) + "notes.txt" + std::string(ansi::reset);
    CHECK(lines.at(1).ends_with(red_tool));
    CHECK(lines.at(2).ends_with(white_notes));
}

TEST(formatter_total_sums_sizes)
{
    auto lines = run_format({ make_file("a", 1024, 1, 1, "kim", "staff"), make_file("b", 1024, 2, 1, "kim", "staff") },
                            plain_config());
    CHECK_EQ(lines.at(0), "total 2 KiB");
}

static std::time_t time_at(int year)
{
    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = 0;
    tm.tm_mday = 2;
    tm.tm_hour = 3;
    tm.tm_min = 4;
    tm.tm_sec = 5;
    tm.tm_isdst = -1;
    return std::mktime(&tm);
}

TEST(formatter_date_column_follows_date_field)
{
    FileAttributes f = make_file("a", 10, 5, 1, "kim", "staff");
    f.create_time = time_at(2018);
    f.modify_time = time_at(2019);
    f.access_time = time_at(2021);

    Config c = plain_config();

    c.date_field = DateField::Created;
    CHECK(run_format({ f }, c).at(1).find("2018-01-02 03:04:05") != std::string::npos);

    c.date_field = DateField::Modified;
    CHECK(run_format({ f }, c).at(1).find("2019-01-02 03:04:05") != std::string::npos);

    c.date_field = DateField::Accessed;
    CHECK(run_format({ f }, c).at(1).find("2021-01-02 03:04:05") != std::string::npos);
}

TEST(formatter_missing_selected_date_shows_question_marks)
{
    FileAttributes f = make_file("a", 10, 5, 1, "kim", "staff");
    f.access_time.reset();

    Config c = plain_config();
    c.date_field = DateField::Accessed;
    CHECK(run_format({ f }, c).at(1).find(" ??? a") != std::string::npos);
}

TEST(formatter_full_path_joins_dir_and_name)
{
    auto dirp = std::make_shared<const fs::path>("/tmp/x");
    auto f = make_file("a.txt", 0, 1, 2, "kim", "staff", FileType::Regular);
    f.dir = dirp;
    auto dot = make_file(".", 0, 1, 2, "kim", "staff", FileType::Directory);
    dot.dir = dirp;
    auto dotdot = make_file("..", 0, 1, 2, "kim", "staff", FileType::Directory);
    dotdot.dir = std::make_shared<const fs::path>("/tmp");
    Config c = plain_config();
    c.show_full_path = true;
    auto lines = run_format({ f, dot, dotdot }, c);
    CHECK(lines.at(1).ends_with(" /tmp/x/a.txt"));
    CHECK(lines.at(2).ends_with(" /tmp/x/"));
    CHECK(lines.at(3).ends_with(" /tmp/"));
}

TEST(formatter_short_prints_only_names)
{
    Config c = plain_config();
    c.short_names = true;
    auto lines = run_format(
        { make_file("a", 10, 5, 1, "kim", "staff"), make_file("sub", 0, 6, 2, "kim", "staff", FileType::Directory) },
        c);
    CHECK_EQ(lines.size(), size_t{ 2 }); // no total line
    CHECK_EQ(lines.at(0), "a");
    CHECK_EQ(lines.at(1), "sub/");
}

TEST(formatter_short_omits_symlink_target)
{
    test::TempDir dir;
    dir.write("real", "x");
    fs::create_symlink("real", dir.path() / "link");
    auto link = make_file("link", 0, 1, 1, "kim", "staff", FileType::Symlink);
    link.dir = std::make_shared<const fs::path>(dir.path());
    Config c = plain_config();
    c.short_names = true;
    CHECK_EQ(run_format({ link }, c).at(0), "link");
    c.short_names = false;
    CHECK(run_format({ link }, c).at(1).ends_with(" link -> real"));
}

TEST(formatter_short_honours_full_path_and_colors)
{
    auto f = make_file("a.txt", 0, 1, 1, "kim", "staff");
    f.dir = std::make_shared<const fs::path>("/tmp/x");
    Config c = plain_config();
    c.short_names = true;
    c.show_full_path = true;
    CHECK_EQ(run_format({ f }, c).at(0), "/tmp/x/a.txt");

    c.use_colors = true;
    auto colored = run_format({ f }, c).at(0);
    CHECK(colored.starts_with("\x1b["));
    CHECK(colored.find("/tmp/x/a.txt") != std::string::npos);
}

// Whole pipeline: -A drops . and .., sorting flags reorder, --short prints just the names
TEST(formatter_short_end_to_end_with_A_and_sorting)
{
    test::TempDir dir;
    dir.write("b.txt", "bbbb");
    dir.write("a.txt", "a");
    dir.write(".hidden", "hhhhhhhh");

    Config c = plain_config();
    c.short_names = true;
    c.show_dot_entries = false; // -A

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), c.show_all, c.show_dot_entries);

    scanner.sort_files(files, c); // by name
    CHECK((run_format(files, c) == std::vector<std::string>{ ".hidden", "a.txt", "b.txt" }));

    c.sort_order = Config::SortOrder::Size;
    scanner.sort_files(files, c);
    CHECK((run_format(files, c) == std::vector<std::string>{ "a.txt", "b.txt", ".hidden" }));

    c.reverse_sort = true;
    scanner.sort_files(files, c);
    CHECK((run_format(files, c) == std::vector<std::string>{ ".hidden", "b.txt", "a.txt" }));
}

TEST(formatter_no_inode_column_by_default)
{
    Config c{};
    c.use_colors = false;
    c.show_long_date = true;
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, c);
    CHECK_EQ(lines.at(1), "-rw-r--r-- 1 kim  staff 10 B 2020-01-02 03:04:05 a");
}

TEST(color_by_file_type)
{
    const auto& c = ColorManager::instance();
    CHECK_EQ(c.get_color(FileType::Directory), ansi::cyan);
    CHECK_EQ(c.get_color(FileType::Symlink), ansi::magenta);
    CHECK_EQ(c.get_color(FileType::Socket), ansi::magenta);
    CHECK_EQ(c.get_color(FileType::FIFO), ansi::magenta);
    CHECK_EQ(c.get_color(FileType::BlockDevice), ansi::cyan);
    CHECK_EQ(c.get_color(FileType::CharDevice), ansi::cyan);
    CHECK_EQ(c.get_color(FileType::Regular), ansi::white);
    CHECK_EQ(c.get_color(FileType::Unknown), ansi::white);
}

TEST(color_by_file_attributes_uses_its_type)
{
    const auto& c = ColorManager::instance();
    auto dir = make_file("d", 0, 1, 2, "kim", "staff", FileType::Directory);
    auto file = make_file("f", 0, 1, 1, "kim", "staff");
    CHECK_EQ(c.get_color(dir, false), ansi::cyan);
    CHECK_EQ(c.get_color(file, false), ansi::white);
}

// -G classification: regular files follow their extension, other types keep their type color
TEST(color_classified_by_extension)
{
    const auto& c = ColorManager::instance();
    auto script = make_file("tool.sh", 0, 1, 1, "kim", "staff");
    auto notes = make_file("notes.txt", 0, 1, 1, "kim", "staff");
    auto dir = make_file("build.sh", 0, 1, 2, "kim", "staff", FileType::Directory);
    auto link = make_file("libfoo.sh", 0, 1, 1, "kim", "staff", FileType::Symlink);

    CHECK_EQ(c.get_color(script, true), ansi::green);
    CHECK_EQ(c.get_color(notes, true), ansi::white);
    CHECK_EQ(c.get_color(dir, true), ansi::cyan);
    CHECK_EQ(c.get_color(link, true), ansi::magenta);

    // Without classification regular files fall back to the type color
    CHECK_EQ(c.get_color(script, false), ansi::white);
}

// Executable regular files are red, distinct from executable directories, which
// keep the directory color (the x bit on a directory means traversable, not executable)
TEST(color_executable_files_are_red)
{
    const auto& c = ColorManager::instance();

    auto exe = make_file("tool", 0, 1, 1, "kim", "staff");
    exe.permissions.user_exec = true;
    CHECK_EQ(c.get_color(exe, true), ansi::red);

    // Executability outweighs the extension: an executable script is red, not green
    auto exe_script = make_file("tool.sh", 0, 1, 1, "kim", "staff");
    exe_script.permissions.user_exec = true;
    CHECK_EQ(c.get_color(exe_script, true), ansi::red);

    // Any exec bit counts: group or other alone is enough
    auto group_exe = make_file("tool", 0, 1, 1, "kim", "staff");
    group_exe.permissions.group_exec = true;
    CHECK_EQ(c.get_color(group_exe, true), ansi::red);
    auto other_exe = make_file("tool", 0, 1, 1, "kim", "staff");
    other_exe.permissions.other_exec = true;
    CHECK_EQ(c.get_color(other_exe, true), ansi::red);

    // Executable directories stay cyan
    auto exe_dir = make_file("bin", 0, 1, 2, "kim", "staff", FileType::Directory);
    exe_dir.permissions.user_exec = true;
    CHECK_EQ(c.get_color(exe_dir, true), ansi::cyan);

    // Without classification executable files fall back to the type color
    CHECK_EQ(c.get_color(exe, false), ansi::white);
}

TEST(color_by_name)
{
    const auto& c = ColorManager::instance();
    CHECK_EQ(c.get_color(std::string("sub/")), ansi::cyan);
    for (const char* ext : { "sh", "bash", "zsh", "c", "cpp", "h", "o", "a", "bin", "exe" })
    {
        CHECK_EQ(c.get_color(std::string("tool.") + ext), ansi::green);
    }
    CHECK_EQ(c.get_color(std::string("notes.txt")), ansi::white);
    CHECK_EQ(c.get_color(std::string("README")), ansi::white);
}

// Without -l only the (padded) size is shown before the name
TEST(formatter_non_long_format_shows_size_and_name)
{
    Config c = plain_config();
    c.show_long_format = false;
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, c);

    CHECK_EQ(lines.size(), size_t{ 2 });
    CHECK_EQ(lines.at(0), "total 10 B");
    CHECK_EQ(lines.at(1), " 5  10 a");
}

// -F without a dir has nothing to join, so the plain name is shown
TEST(formatter_full_path_without_dir_shows_name)
{
    Config c = plain_config();
    c.show_full_path = true;
    auto lines = run_format({ make_file("a", 10, 5, 1, "kim", "staff") }, c);
    CHECK(lines.at(1).ends_with(" a"));
}

TEST(formatter_directory_name_already_ending_in_slash_gets_no_second_slash)
{
    auto lines = run_format({ make_file("sub/", 0, 1, 2, "kim", "staff", FileType::Directory) }, plain_config());
    CHECK(lines.at(1).ends_with(" sub/"));
}

TEST(formatter_symlink_target_is_shown)
{
    test::TempDir dir;
    dir.write("real", "x");
    fs::create_symlink("real", dir.path() / "link");
    auto link = make_file("link", 4, 7, 1, "kim", "staff", FileType::Symlink);
    link.dir = std::make_shared<const fs::path>(dir.path());
    auto lines = run_format({ link }, plain_config());
    CHECK(lines.at(1).ends_with(" link -> real"));
}

// A link that can't be read just shows its name
TEST(formatter_symlink_with_unreadable_target_shows_only_name)
{
    test::TempDir dir;
    auto link = make_file("missing", 4, 7, 1, "kim", "staff", FileType::Symlink);
    link.dir = std::make_shared<const fs::path>(dir.path());
    auto lines = run_format({ link }, plain_config());
    CHECK(lines.at(1).ends_with(" missing"));
}

TEST(formatter_symlink_without_dir_reads_relative_to_cwd)
{
    test::TempDir dir;
    dir.write("real", "x");
    fs::create_symlink("real", dir.path() / "link");
    auto link = make_file("link", 4, 7, 1, "kim", "staff", FileType::Symlink);

    auto old_cwd = fs::current_path();
    fs::current_path(dir.path());
    auto lines = run_format({ link }, plain_config());
    fs::current_path(old_cwd);

    CHECK(lines.at(1).ends_with(" link -> real"));
}

// Owner/group names that couldn't be resolved fall back to the numeric ids
TEST(formatter_missing_names_fall_back_to_ids)
{
    auto file = make_file("a", 10, 5, 1, "kim", "staff");
    file.owner_name.reset();
    file.group_name.reset();
    auto lines = run_format({ file }, plain_config());
    CHECK(lines.at(1).find(" 501  20 ") != std::string::npos); // owner column is padded to 4
}

TEST(formatter_without_human_readable_shows_raw_sizes)
{
    Config c = plain_config();
    c.show_human_readable = false;
    auto lines = run_format({ make_file("a", 2048, 5, 1, "kim", "staff") }, c);
    CHECK(lines.at(1).find(" 2048 ") != std::string::npos);
}
