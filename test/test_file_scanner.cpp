#include "file_scanner.hpp"
#include "test.hpp"
#include <algorithm>
#include <sys/stat.h>

using namespace dir;
namespace fs = std::filesystem;

static std::vector<std::string> names(const FileScanner::FileList& files)
{
    std::vector<std::string> out;
    for (const auto& f : files)
    {
        out.push_back(f.name);
    }
    return out;
}

static const FileAttributes* find(const FileScanner::FileList& files, const std::string& name)
{
    auto it = std::find_if(files.begin(), files.end(), [&](const FileAttributes& f) { return f.name == name; });
    return it == files.end() ? nullptr : &*it;
}

// Restores a directory's mode when it goes out of scope, even via exception,
// so a 000-mode directory can't outlive the test (TempDir cleanup and the
// next run would be stuck on it)
struct ModeGuard
{
    fs::path path;
    fs::perms saved;
    explicit ModeGuard(fs::path p) : path(std::move(p)), saved(fs::status(path).permissions()) {}
    ~ModeGuard()
    {
        std::error_code ec;
        fs::permissions(path, saved, fs::perm_options::replace, ec);
    }
};

// Fixture: a.txt (5 bytes), b.txt (10 bytes, 0755), .hidden, sub/
static void populate(const test::TempDir& dir)
{
    dir.write("a.txt", "12345");
    auto b = dir.write("b.txt", "0123456789");
    ::chmod(b.c_str(), 0755);
    dir.write(".hidden", "x");
    dir.mkdir("sub");
}

TEST(scanner_lists_entries_with_dot_and_dotdot)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);
    auto n = names(files);
    std::sort(n.begin(), n.end());

    CHECK_EQ(n.size(), size_t{ 6 });
    CHECK((n == std::vector<std::string>{ ".", "..", ".hidden", "a.txt", "b.txt", "sub" }));
}

TEST(scanner_hides_dotfiles_unless_show_all)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), false);

    CHECK(find(files, ".hidden") == nullptr);
    CHECK(find(files, "a.txt") != nullptr);
    // . and .. are always listed
    CHECK(find(files, ".") != nullptr);
    CHECK(find(files, "..") != nullptr);
}

TEST(scanner_fills_attributes)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);

    const auto* a = find(files, "a.txt");
    const auto* b = find(files, "b.txt");
    const auto* sub = find(files, "sub");
    CHECK(a != nullptr && b != nullptr && sub != nullptr);
    if (!a || !b || !sub)
        return;

    CHECK_EQ(a->type, FileType::Regular);
    CHECK_EQ(a->size, uintmax_t{ 5 });
    CHECK_EQ(b->size, uintmax_t{ 10 });
    CHECK(a->inode != 0);
    CHECK(a->nlinks >= 1);
    if (const auto uid = a->uid)
        CHECK_EQ(*uid, ::getuid());
    CHECK(a->modify_time.has_value());
    CHECK(a->owner_name != nullptr);

    CHECK(a->is_regular());
    CHECK(!sub->is_regular());
    CHECK(sub->is_directory());
    CHECK_EQ(sub->type, FileType::Directory);

    CHECK(b->permissions.user_exec);
    CHECK(b->permissions.other_read);
    CHECK(!b->permissions.other_write);
    CHECK(!a->permissions.user_exec);
}

TEST(scanner_sort_by_name)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);
    Config c{};
    scanner.sort_files(files, c);

    CHECK((names(files) == std::vector<std::string>{ ".", "..", ".hidden", "a.txt", "b.txt", "sub" }));

    c.reverse_sort = true;
    scanner.sort_files(files, c);
    CHECK_EQ(files.front().name, "sub");
    CHECK_EQ(files.back().name, ".");
}

TEST(scanner_sort_by_size)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);
    Config c{};
    c.sort_order = Config::SortOrder::Size;
    scanner.sort_files(files, c);

    auto pos = [&](const std::string& name)
    {
        return std::find_if(files.begin(), files.end(), [&](const FileAttributes& f) { return f.name == name; })
               - files.begin();
    };
    CHECK(pos(".hidden") < pos("a.txt")); // 1 byte < 5 bytes
    CHECK(pos("a.txt") < pos("b.txt"));   // 5 bytes < 10 bytes
}

TEST(scanner_scan_paths_directory)
{
    test::TempDir dir;
    populate(dir);

    Config c{};
    c.paths = { dir.path().string() };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK(find(files, "a.txt") != nullptr);
    CHECK(find(files, "sub") != nullptr);
}

TEST(scanner_scan_paths_single_file)
{
    test::TempDir dir;
    populate(dir);

    Config c{};
    c.paths = { (dir.path() / "a.txt").string() };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK_EQ(files.size(), size_t{ 1 });
    CHECK_EQ(files.at(0).name, "a.txt");
    CHECK_EQ(files.at(0).size, uintmax_t{ 5 });
}

// -d: stat the entry itself instead of listing its contents
TEST(scanner_directory_only_does_not_enumerate)
{
    test::TempDir dir;
    populate(dir);

    Config c{};
    c.show_directory_only = true;
    c.paths = { dir.path().string() };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK_EQ(files.size(), size_t{ 1 });
    CHECK_EQ(files.at(0).name, dir.path().filename().string());
    CHECK(files.at(0).is_directory());
}

// -d on "." and ".." keeps dir as the entry's own (absolute, normalized) path
TEST(scanner_directory_only_dot_and_dotdot_use_own_path)
{
    Config c{};
    c.show_directory_only = true;
    c.paths = { ".", ".." };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK_EQ(files.size(), size_t{ 2 });
    if (files.size() != 2)
        return;

    CHECK_EQ(files.at(0).name, ".");
    CHECK_EQ(files.at(1).name, "..");
    CHECK(files.at(0).dir != nullptr && files.at(1).dir != nullptr);
    if (!files.at(0).dir || !files.at(1).dir)
        return;
    CHECK_EQ(*files.at(0).dir, fs::current_path().lexically_normal());
    CHECK_EQ(*files.at(1).dir, fs::current_path().parent_path());
}

// -d with no paths stats "." itself
TEST(scanner_directory_only_without_paths_uses_cwd)
{
    Config c{};
    c.show_directory_only = true;

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK_EQ(files.size(), size_t{ 1 });
    if (files.size() != 1 || !files.at(0).dir)
        return;
    CHECK_EQ(files.at(0).name, ".");
    CHECK_EQ(*files.at(0).dir, fs::current_path().lexically_normal());
}

// -d on the filesystem root: no filename, so dir is the root itself
TEST(scanner_directory_only_root_uses_own_path)
{
    Config c{};
    c.show_directory_only = true;
    c.paths = { "/" };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK_EQ(files.size(), size_t{ 1 });
    if (files.size() != 1 || !files.at(0).dir)
        return;
    CHECK_EQ(files.at(0).name, "/");
    CHECK_EQ(*files.at(0).dir, fs::path("/"));
}

// No paths and no -d: list the current directory
TEST(scanner_scan_paths_without_paths_lists_cwd)
{
    test::TempDir dir;
    populate(dir);

    auto old_cwd = fs::current_path();
    fs::current_path(dir.path());

    Config c{};
    FileScanner scanner;
    auto files = scanner.scan_paths(c);

    Config hidden{};
    hidden.show_all = false;
    auto visible = scanner.scan_paths(hidden);

    fs::current_path(old_cwd); // restore before any CHECK can return

    CHECK(find(files, "a.txt") != nullptr);
    CHECK(find(files, "sub") != nullptr);
    CHECK(find(files, ".hidden") != nullptr);
    CHECK(find(visible, ".hidden") == nullptr);
    CHECK(find(visible, "a.txt") != nullptr);
}

// -d with no paths while the cwd is the filesystem root: the entry is still named ".", dir is "/"
TEST(scanner_directory_only_without_paths_in_root)
{
    auto old_cwd = fs::current_path();
    fs::current_path("/");

    Config c{};
    c.show_directory_only = true;
    FileScanner scanner;
    auto files = scanner.scan_paths(c);

    fs::current_path(old_cwd); // restore before any CHECK can return

    CHECK_EQ(files.size(), size_t{ 1 });
    if (files.size() != 1 || !files.at(0).dir)
        return;
    CHECK_EQ(files.at(0).name, ".");
    CHECK_EQ(*files.at(0).dir, fs::path("/"));
}

TEST(scanner_filter_files_keeps_everything_by_default)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);

    Config c{};
    auto filtered = scanner.filter_files(files, c);
    CHECK_EQ(names(filtered), names(files));
}

// -d keeps only directories (including . and ..)
TEST(scanner_filter_files_directory_only_drops_non_directories)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);

    Config c{};
    c.show_directory_only = true;
    auto filtered = scanner.filter_files(files, c);

    CHECK(!filtered.empty());
    for (const auto& f : filtered)
        CHECK(f.is_directory());
    CHECK(find(filtered, "sub") != nullptr);
    CHECK(find(filtered, "a.txt") == nullptr);
    CHECK(find(filtered, "b.txt") == nullptr);
    CHECK(find(filtered, ".hidden") == nullptr);
}

TEST(scanner_filter_files_empty_input)
{
    FileScanner scanner;
    Config c{};
    c.show_directory_only = true;
    CHECK(scanner.filter_files({}, c).empty());
}

TEST(scanner_missing_path_is_skipped)
{
    test::TempDir dir;

    Config c{};
    c.paths = { (dir.path() / "nope").string() };

    FileScanner scanner;
    CHECK(scanner.scan_paths(c).empty());
}

// A path behind a directory without search permission must not throw: the
// no-error_code overloads of fs::is_directory/fs::exists throw on EACCES and
// nothing catches them (the real binary aborts). The entry is skipped instead.
TEST(scanner_scan_paths_inaccessible_path_does_not_throw)
{
    test::TempDir dir;
    const auto locked = dir.mkdir("locked");
    dir.write("locked/inside.txt", "x");

    // Restore the original mode even if the body throws, so TempDir's
    // remove_all (and the next run) is not stuck on a 000-mode directory
    const ModeGuard guard{ locked };

    fs::permissions(locked, fs::perms::none);

    Config c{};
    c.paths = { (locked / "inside.txt").string() };

    FileScanner scanner;
    auto files = scanner.scan_paths(c); // throws filesystem_error before the fix
    CHECK(files.empty());
}

// scan_paths records a (path, message) pair for every command-line path it
// could not stat: EACCES behind an unsearchable directory, ENOENT for a
// missing one. main() prints them and exits nonzero.
TEST(scanner_scan_paths_records_errors_for_unstattable_paths)
{
    test::TempDir dir;
    const auto locked = dir.mkdir("locked");
    dir.write("locked/inside.txt", "x");
    const ModeGuard guard{ locked };
    fs::permissions(locked, fs::perms::none);

    Config c{};
    c.paths = { (locked / "inside.txt").string(), (dir.path() / "nope").string() };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK(files.empty());

    const auto& errors = scanner.errors();
    CHECK_EQ(errors.size(), size_t{ 2 });
    if (errors.size() != 2)
        return;
    CHECK_EQ(errors[0].first, (locked / "inside.txt").string());
    CHECK_EQ(errors[0].second, std::string{ "Permission denied" });
    CHECK_EQ(errors[1].first, (dir.path() / "nope").string());
    CHECK_EQ(errors[1].second, std::string{ "No such file or directory" });
}

// A broken symlink named on the command line is shown as the link itself,
// like ls does — not reported as missing, not skipped
TEST(scanner_scan_paths_broken_symlink_is_listed_not_reported)
{
    test::TempDir dir;
    std::filesystem::create_symlink("/nonexistent-target", dir.path() / "broken");

    Config c{};
    c.paths = { (dir.path() / "broken").string() };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK(scanner.errors().empty());
    CHECK_EQ(files.size(), size_t{ 1 });
    if (files.size() != 1)
        return;
    CHECK_EQ(files.at(0).name, "broken");
    CHECK(files.at(0).is_symlink());
}

TEST(scanner_fills_all_timestamps)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);
    const auto* a = find(files, "a.txt");
    CHECK(a != nullptr);
    if (!a)
        return;

    CHECK(a->create_time.has_value());
    CHECK(a->access_time.has_value());
    CHECK(a->modify_time.has_value());
    CHECK(a->date(DateField::Created) == a->create_time);
    CHECK(a->date(DateField::Accessed) == a->access_time);
    CHECK(a->date(DateField::Modified) == a->modify_time);
}

// --date also selects the key for time sorting
TEST(scanner_time_sort_uses_selected_date)
{
    FileScanner scanner;
    auto make = [](std::string name, std::time_t mod, std::time_t acc)
    {
        FileAttributes f;
        f.name = std::move(name);
        f.modify_time = mod;
        f.access_time = acc;
        f.create_time = mod;
        return f;
    };
    // "x" is oldest by mtime but newest by atime; "y" the reverse
    FileScanner::FileList files = { make("x", 100, 900), make("y", 500, 200) };

    Config c{};
    c.sort_order = Config::SortOrder::Time;

    c.date_field = DateField::Modified;
    scanner.sort_files(files, c);
    CHECK_EQ(files.front().name, "x");

    c.date_field = DateField::Accessed;
    scanner.sort_files(files, c);
    CHECK_EQ(files.front().name, "y");
}

TEST(scanner_entries_share_dir_and_dotdot_gets_parent)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);
    const auto* a = find(files, "a.txt");
    const auto* b = find(files, "b.txt");
    const auto* dot = find(files, ".");
    const auto* dotdot = find(files, "..");
    CHECK(a && b && dot && dotdot);

    CHECK(a->dir == b->dir);   // one shared allocation per listing
    CHECK(dot->dir == a->dir); // "." reuses it
    CHECK(dotdot->dir != a->dir);

    auto base = std::filesystem::absolute(dir.path()).lexically_normal();
    if (!base.has_filename())
        base = base.parent_path();
    CHECK_EQ(a->dir->string(), base.string());
    CHECK_EQ(dot->dir->string(), base.string());
    CHECK_EQ(dotdot->dir->string(), base.parent_path().string());
}

TEST(scanner_can_omit_dot_and_dotdot)
{
    test::TempDir dir;
    populate(dir);

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true, false);
    auto n = names(files);
    std::sort(n.begin(), n.end());
    CHECK((n == std::vector<std::string>{ ".hidden", "a.txt", "b.txt", "sub" }));
}

TEST(scanner_reports_symlinks_as_symlinks)
{
    test::TempDir dir;
    dir.write("real", "x");
    std::filesystem::create_symlink("real", dir.path() / "link");

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);
    const auto* link = find(files, "link");
    CHECK(link != nullptr);
    CHECK(link->is_symlink());
}

// ls -l shows the link's own size (st_size from lstat), not the target's
TEST(scanner_symlink_size_is_the_link_not_the_target)
{
    test::TempDir dir;
    dir.write("real", std::string(1000, 'x'));
    std::filesystem::create_symlink("real", dir.path() / "link");

    FileScanner scanner;
    auto files = scanner.scan_directory(dir.path(), true);
    const auto* link = find(files, "link");
    CHECK(link != nullptr);
    if (!link)
        return;

    struct stat st{};
    CHECK(::lstat((dir.path() / "link").c_str(), &st) == 0);
    CHECK_EQ(link->size, static_cast<uintmax_t>(st.st_size)); // length of "real", not 1000
}

TEST(scanner_stat_of_missing_path_leaves_defaults)
{
    Config c{};
    c.show_directory_only = true;
    c.paths = { "/definitely/not/here" };

    FileScanner scanner;
    auto files = scanner.scan_paths(c);
    CHECK_EQ(files.size(), size_t{ 1 });
    if (files.size() != 1)
        return;
    CHECK_EQ(files.at(0).type, FileType::Unknown);
    CHECK_EQ(files.at(0).size, uintmax_t{ 0 });
    CHECK(files.at(0).owner_name == nullptr);
}

// If the current directory no longer exists a relative path can't be made absolute, so it is kept
// as is
TEST(scanner_directory_only_relative_path_kept_when_cwd_is_gone)
{
    auto old_cwd = fs::current_path();
    FileScanner::FileList files;
    {
        test::TempDir dir;
        fs::current_path(dir.path());
        fs::remove(dir.path());

        Config c{};
        c.show_directory_only = true;
        c.paths = { "x" };
        FileScanner scanner;
        files = scanner.scan_paths(c);
        fs::current_path(old_cwd);
    }

    CHECK_EQ(files.size(), size_t{ 1 });
    if (files.size() != 1 || !files.at(0).dir)
        return;
    CHECK_EQ(files.at(0).name, "x");
    CHECK(files.at(0).dir->empty());
}

TEST(scanner_owner_and_group_lookup)
{
    FileAttributes none;
    detail::resolve_owner_and_group(none); // uid/gid are -1: nothing to look up
    CHECK(none.owner_name == nullptr);
    CHECK(none.group_name == nullptr);

    FileAttributes me;
    me.uid = static_cast<int>(::getuid());
    me.gid = static_cast<int>(::getgid());
    detail::resolve_owner_and_group(me);
    CHECK(me.owner_name != nullptr);
    CHECK(me.group_name != nullptr);
    if (me.owner_name)
        CHECK_EQ(*me.owner_name, ::getpwuid(static_cast<uid_t>(::getuid()))->pw_name);
    if (me.group_name)
        CHECK_EQ(*me.group_name, ::getgrgid(static_cast<gid_t>(::getgid()))->gr_name);

    FileAttributes nobody; // ids with no passwd/group entry
    nobody.uid = 0x7ffffff0;
    nobody.gid = 0x7ffffff0;
    detail::resolve_owner_and_group(nobody);
    CHECK(nobody.owner_name == nullptr);
    CHECK(nobody.group_name == nullptr);
}

// The cache hands out one shared string per id, so a directory with 100s of
// files by the same owner stores the owner name once
TEST(scanner_owner_and_group_names_are_shared_per_id)
{
    const auto uid = static_cast<int>(::getuid());
    const auto gid = static_cast<int>(::getgid());

    FileAttributes a, b;
    a.uid = b.uid = uid;
    a.gid = b.gid = gid;
    detail::resolve_owner_and_group(a);
    detail::resolve_owner_and_group(b);

    CHECK(a.owner_name == b.owner_name); // same shared_ptr, not two copies
    CHECK(a.group_name == b.group_name);
    CHECK(a.owner_name != nullptr);

    // Unknown ids are cached (as null) the same way: the getter is not
    // re-run for a repeated id
    FileAttributes n1, n2;
    n1.uid = n2.uid = 0x7ffffff0;
    n1.gid = n2.gid = 0x7ffffff0;
    detail::resolve_owner_and_group(n1);
    detail::resolve_owner_and_group(n2);
    CHECK(n1.owner_name == n2.owner_name);
    CHECK(n1.owner_name == nullptr);
    CHECK(n1.group_name == n2.group_name);
    CHECK(n1.group_name == nullptr);
}

// A cache built with a counting getter proves the lookup runs at most once
// per id: hits and misses are both memoised.
TEST(scanner_name_cache_queries_each_id_once)
{
    int calls = 0;
    auto cache = detail::make_name_cache<uid_t>(
        [&](uid_t uid) -> std::optional<std::string>
        {
            ++calls;
            if (uid == 42)
                return std::string{ "forty-two" };
            return std::nullopt;
        });

    CHECK(cache.get(7) == nullptr);
    CHECK(cache.get(7) == nullptr);
    CHECK_EQ(calls, 1); // the miss was cached, the getter was not re-run

    const auto hit = cache.get(42);
    CHECK(hit != nullptr);
    CHECK_EQ(*hit, std::string{ "forty-two" });
    CHECK(cache.get(42) == hit); // same shared string both times
    CHECK_EQ(calls, 2);

    // reset() drops the memo, so the next lookup goes back to the getter
    cache.reset();
    const auto again = cache.get(42);
    CHECK_EQ(*again, std::string{ "forty-two" });
    CHECK_EQ(calls, 3);
    CHECK(cache.get(42) == again); // and is memoised anew
    CHECK_EQ(calls, 3);
}

TEST(scanner_sort_empty_list_is_a_no_op)
{
    FileScanner scanner;
    FileScanner::FileList files;
    scanner.sort_files(files, Config{});
    CHECK(files.empty());
}

static FileAttributes sortable(std::string name, FileType type, std::optional<std::time_t> mtime)
{
    FileAttributes f;
    f.name = std::move(name);
    f.type = type;
    f.modify_time = mtime;
    return f;
}

// Time sort orders ties (same date) by name, regardless of input order
TEST(scanner_time_sort_uses_name_sort_for_ties)
{
    FileScanner scanner;
    Config c{};
    c.sort_order = Config::SortOrder::Time;

    FileScanner::FileList files = { sortable("b", FileType::Regular, std::time_t{ 5 }),
                                    sortable("a", FileType::Regular, std::time_t{ 5 }) };
    scanner.sort_files(files, c);
    CHECK_EQ(names(files), (std::vector<std::string>{ "a", "b" }));

    FileScanner::FileList other = { sortable("b", FileType::Regular, std::time_t{ 5 }),
                                    sortable("a", FileType::Regular, std::time_t{ 5 }),
                                    sortable("c", FileType::Regular, std::time_t{ 1 }) };
    scanner.sort_files(other, c);
    CHECK_EQ(names(other), (std::vector<std::string>{ "c", "a", "b" }));
}

TEST(scanner_sort_by_type_orders_by_file_type)
{
    FileScanner scanner;
    Config c{};
    c.sort_order = Config::SortOrder::Type;

    // Extension-based sorting: .cpp < .txt alphabetically, then name within same extension
    FileScanner::FileList files = { sortable("b.txt", FileType::Regular, std::nullopt),
                                    sortable("a.txt", FileType::Regular, std::nullopt),
                                    sortable("c.cpp", FileType::Regular, std::nullopt) };
    scanner.sort_files(files, c);
    // .cpp comes before .txt, then alphabetical by name
    CHECK(files[0].name == "c.cpp");
    CHECK(files[1].name == "a.txt");
    CHECK(files[2].name == "b.txt");

    // Names with no extension (or only a trailing dot) sort first, by name
    FileScanner::FileList dotted = { sortable("b.txt", FileType::Regular, std::nullopt),
                                     sortable("Makefile", FileType::Regular, std::nullopt),
                                     sortable("trailing.", FileType::Regular, std::nullopt),
                                     sortable("a.txt", FileType::Regular, std::nullopt) };
    scanner.sort_files(dotted, c);
    CHECK_EQ(names(dotted), (std::vector<std::string>{ "Makefile", "trailing.", "a.txt", "b.txt" }));
}

// -f: no sorting, the entries are all kept
TEST(scanner_sort_none_keeps_every_entry)
{
    FileScanner scanner;
    Config c{};
    c.sort_order = Config::SortOrder::None;

    FileScanner::FileList files = { sortable("b", FileType::Regular, std::nullopt),
                                    sortable("a", FileType::Regular, std::nullopt) };
    scanner.sort_files(files, c);
    CHECK_EQ(files.size(), size_t{ 2 });
    CHECK(find(files, "a") != nullptr);
    CHECK(find(files, "b") != nullptr);
}
