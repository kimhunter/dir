#include "file_scanner.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>

#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace dir
{

// Look up the owner and group names for attr.uid / attr.gid (left unset when unknown).
// The caches are function-local statics: they live for the whole run, so a
// listing of 100s of files hits getpwuid/getgrgid at most once per id.
void detail::resolve_owner_and_group(FileAttributes& attr)
{
    static auto owner_cache = detail::make_name_cache<uid_t>(
        [](uid_t uid) -> std::optional<std::string>
        {
            if (const auto* pw = ::getpwuid(uid))
                return std::string{ pw->pw_name };
            return std::nullopt;
        });

    static auto group_cache = detail::make_name_cache<gid_t>(
        [](gid_t gid) -> std::optional<std::string>
        {
            if (const auto* gr = ::getgrgid(gid))
                return std::string{ gr->gr_name };
            return std::nullopt;
        });

    if (attr.uid)
        attr.owner_name = owner_cache.get(attr.uid.value());
    if (attr.gid)
        attr.group_name = group_cache.get(attr.gid.value());
}

namespace
{
using SharedPath = std::shared_ptr<const fs::path>;

// Populate attr from lstat (left untouched when the path can't be stat'ed)
void fill_from_stat(FileAttributes& attr, const fs::path& path)
{
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0)
        return;

    std::error_code ec;
    const auto status = fs::symlink_status(path, ec); // do not follow symlinks
    attr.type = detail::classify_file(status);
    attr.permissions = detail::get_permissions(status.permissions());

    if (attr.type == FileType::Regular)
    {
        const auto size = fs::file_size(path, ec);
        attr.size = ec ? 0 : size;
    }
    else
    {
        // Directories and symlinks report their own st_size (ls -l semantics):
        // fs::file_size would follow a symlink to its target's size
        attr.size = static_cast<std::uintmax_t>(st.st_size);
    }

    attr.nlinks = st.st_nlink;
    attr.uid = static_cast<int>(st.st_uid);
    attr.gid = static_cast<int>(st.st_gid);
    attr.inode = st.st_ino;
#ifdef __APPLE__
    attr.create_time = st.st_birthtime;
#else
    attr.create_time = st.st_ctime; // no portable birth time: use inode change time
#endif
    attr.access_time = st.st_atime;
    attr.modify_time = st.st_mtime;
    attr.change_time = st.st_ctime;

    detail::resolve_owner_and_group(attr);
}

// Absolute, normalized path without a trailing slash (symlinks are not resolved)
fs::path make_absolute(const fs::path& p)
{
    std::error_code ec;
    auto abs = fs::absolute(p, ec).lexically_normal();
    if (abs.empty())
        return p;
    if (!abs.has_filename() && abs != abs.root_path())
        return abs.parent_path();
    return abs;
}

FileAttributes make_entry(std::string name, const fs::path& path, SharedPath parent)
{
    FileAttributes attr;
    attr.name = std::move(name);
    attr.dir = std::move(parent);
    fill_from_stat(attr, path);
    return attr;
}

// Entry for a path named on the command line (a file, or the target of -d)
FileAttributes make_named_entry(const fs::path& path)
{
    const auto full = make_absolute(path);

    auto name = path.filename().string();
    if (name.empty()) // trailing slash ("src/") or root
        name = full.has_filename() ? full.filename().string() : "/";

    const bool is_self = name == "." || name == ".." || !full.has_filename();
    auto parent = std::make_shared<const fs::path>(is_self ? full : full.parent_path());
    return make_entry(std::move(name), path, std::move(parent));
}

char to_lower(unsigned char c) { return static_cast<char>(std::tolower(c)); }

std::string_view get_extension(std::string_view name)
{
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == name.size() - 1)
        return {};
    return name.substr(dot);
}

// Order by extension (case-insensitive), then by name
bool extension_less(const FileAttributes& a, const FileAttributes& b)
{
    const auto ext_a = get_extension(a.name);
    const auto ext_b = get_extension(b.name);

    if (!std::ranges::equal(ext_a, ext_b, {}, to_lower, to_lower))
        return std::ranges::lexicographical_compare(ext_a, ext_b, {}, to_lower, to_lower);
    return a.name < b.name;
}
} // namespace

FileScanner::FileList FileScanner::scan_directory(const fs::path& dir_path, bool show_all, bool show_dot_entries)
{
    FileList files;
    const auto dir_abs = std::make_shared<const fs::path>(make_absolute(dir_path));

    for (const auto& entry : fs::directory_iterator{ dir_path, fs::directory_options::skip_permission_denied })
    {
        auto name = entry.path().filename().string();
        if (show_all || !name.starts_with('.'))
            files.push_back(make_entry(std::move(name), entry.path(), dir_abs));
    }

    // Add . and .. entries unless suppressed (-A)
    if (show_dot_entries)
    {
        files.push_back(make_entry(".", dir_path, dir_abs));
        files.push_back(make_entry("..", dir_path / "..", std::make_shared<const fs::path>(dir_abs->parent_path())));
    }

    return files;
}

FileScanner::FileList FileScanner::scan_paths(const Config& config)
{
    FileList all_files;
    errors_.clear();

    auto add_path = [&](const fs::path& path)
    {
        // error_code overloads: a path we can't stat (e.g. behind a directory
        // without search permission) is skipped instead of throwing
        std::error_code ec;
        if (config.show_directory_only)
        {
            // Show the entry itself, never enumerate contents
            all_files.push_back(make_named_entry(path));
        }
        else if (fs::is_directory(path, ec))
        {
            auto files = scan_directory(path, config.show_all, config.show_dot_entries);
            std::ranges::move(files, std::back_inserter(all_files));
        }
        else if (ec)
        {
            // stat (which follows symlinks) failed. Report it like ls does,
            // unless the link itself can be lstat'd: a broken symlink is shown
            // as the link. fs::exists can't discriminate: it clears ec for
            // missing paths instead of setting ENOENT.
            std::error_code ec2;
            const auto link_status = fs::symlink_status(path, ec2);
            if (ec2 || link_status.type() == fs::file_type::not_found)
                errors_.emplace_back(path.string(), ec.message());
            else
                all_files.push_back(make_named_entry(path));
        }
        else
        {
            // stat succeeded but the entry is not a directory: a plain file
            all_files.push_back(make_named_entry(path));
        }
    };

    if (config.paths.empty())
        add_path(".");
    else
        std::ranges::for_each(config.paths, add_path);

    return all_files;
}

void FileScanner::sort_files(FileList& files, const Config& config) const
{
    switch (config.sort_order)
    {
        case Config::SortOrder::Name:
            std::ranges::sort(files, {}, &FileAttributes::name);
            break;
        case Config::SortOrder::Time:
            // Entries without a date come first; ties are ordered by name
            std::ranges::sort(files, {}, [field = config.date_field](const FileAttributes& f)
                              { return std::tuple{ f.date(field), std::string_view{ f.name } }; });
            break;
        case Config::SortOrder::Type:
            std::ranges::sort(files, extension_less);
            break;
        case Config::SortOrder::Size:
        default:
            std::ranges::sort(files, {}, &FileAttributes::size);
            break;
    }

    if (config.reverse_sort)
        std::ranges::reverse(files);
}

FileScanner::FileList FileScanner::filter_files(const FileList& files, const Config& config) const
{
    if (!config.show_directory_only)
        return files;

    return files | std::views::filter([](const FileAttributes& f) { return f.is_directory(); })
           | std::ranges::to<FileList>();
}

} // namespace dir
