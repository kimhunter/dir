#include "file_scanner.hpp"
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <format>

using namespace std;

namespace dir
{

// Look up the owner and group names for attr.uid / attr.gid (left unset when unknown)
void detail::resolve_owner_and_group(FileAttributes &attr)
{
    if (attr.uid >= 0)
    {
        auto owner = getpwuid(static_cast<uid_t>(attr.uid));
        if (owner)
        {
            attr.owner_name = owner->pw_name;
        }
    }
    if (attr.gid >= 0)
    {
        auto group = getgrgid(static_cast<gid_t>(attr.gid));
        if (group)
        {
            attr.group_name = group->gr_name;
        }
    }
}

// Helper: populate a FileAttributes from lstat (left untouched when the path can't be stat'ed)
static void fill_from_stat(FileAttributes &attr, const std::filesystem::path &path)
{
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0)
        return;

    error_code ec;
    auto status = filesystem::symlink_status(path, ec); // do not follow symlinks
    attr.type = detail::classify_file(status);
    attr.size = filesystem::file_size(path, ec);
    if (ec)
        attr.size = 0;
    attr.permissions = detail::get_permissions(status.permissions());

    attr.nlinks = st.st_nlink;
    attr.uid = static_cast<int>(st.st_uid);
    attr.gid = static_cast<int>(st.st_gid);
    attr.inode = static_cast<uintmax_t>(st.st_ino);
#ifdef __APPLE__
    attr.create_time = st.st_birthtime;
#else
    attr.create_time = st.st_ctime; // no birth time portably available: use inode change time
#endif
    attr.access_time = st.st_atime;
    attr.modify_time = st.st_mtime;
    attr.change_time = st.st_ctime;

    // On macOS, st_blocks is 0 for directories; use st_size instead
    if (attr.type == FileType::Directory)
    {
        attr.size = static_cast<uintmax_t>(st.st_size);
    }

    detail::resolve_owner_and_group(attr);
}

namespace
{
// Absolute, normalized path without a trailing slash (symlinks are not resolved)
filesystem::path make_absolute(const filesystem::path &p)
{
    error_code ec;
    auto abs = filesystem::absolute(p, ec).lexically_normal();
    if (abs.empty())
        return p;
    if (!abs.has_filename() && abs != abs.root_path())
        abs = abs.parent_path();
    return abs;
}

// Set attr.dir for a single named path (a file, or the target of -d)
void set_dir(FileAttributes &attr, const filesystem::path &p)
{
    auto full = make_absolute(p);
    if (attr.name == "." || attr.name == ".." || !full.has_filename())
        attr.dir = make_shared<const filesystem::path>(std::move(full));
    else
        attr.dir = make_shared<const filesystem::path>(full.parent_path());
}
} // namespace

FileScanner::FileList FileScanner::scan_directory(const filesystem::path &dir_path, bool show_all,
                                                  bool show_dot_entries)
{
    FileList files;

    auto dir = filesystem::directory_iterator{ dir_path, filesystem::directory_options::skip_permission_denied };
    auto dir_abs = make_shared<const filesystem::path>(make_absolute(dir_path));

    for (const auto &entry : dir)
    {
        if (!show_all && entry.path().filename().string().starts_with('.'))
        {
            continue;
        }

        FileAttributes attr;
        fill_from_stat(attr, entry.path());
        attr.name = entry.path().filename().string();
        attr.dir = dir_abs;

        files.push_back(std::move(attr));
    }

    // Add . and .. entries unless suppressed (-A)
    if (show_dot_entries)
    {
        FileAttributes dot;
        dot.name = ".";
        dot.dir = dir_abs;
        fill_from_stat(dot, dir_path);
        files.push_back(std::move(dot));

        // .. entry: try to get parent
        filesystem::path parent = dir_path.parent_path();
        if (parent.empty())
            parent = "/";
        FileAttributes dotdot;
        dotdot.name = "..";
        // New row-specific path: copy of the directory with its last component removed
        dotdot.dir = make_shared<const filesystem::path>(dir_abs->parent_path());
        fill_from_stat(dotdot, parent);
        files.push_back(std::move(dotdot));
    }

    return files;
}

FileScanner::FileList FileScanner::scan_paths(const Config &config)
{
    FileList all_files;

    if (config.paths.empty())
    {
        // Default to current directory
        filesystem::path dir_path = ".";

        if (config.show_directory_only)
        {
            // Show stat for . itself, don't enumerate contents
            FileAttributes attr;
            attr.name = dir_path.filename().string(); // "."
            set_dir(attr, dir_path);
            fill_from_stat(attr, dir_path);
            all_files.push_back(std::move(attr));
        }
        else
        {
            all_files = scan_directory(dir_path, config.show_all, config.show_dot_entries);
        }
    }
    else
    {
        for (const auto &path_str : config.paths)
        {
            filesystem::path path(path_str);

            if (config.show_directory_only)
            {
                // Show stat for the entry itself, never enumerate contents
                FileAttributes attr;
                attr.name = path.filename().string();
                if (attr.name.empty())
                    attr.name = "/"; // root path: filename() returns ""
                set_dir(attr, path);
                fill_from_stat(attr, path);
                all_files.push_back(std::move(attr));
            }
            else if (filesystem::is_directory(path))
            {
                auto files = scan_directory(path, config.show_all, config.show_dot_entries);
                all_files.insert(all_files.end(), make_move_iterator(files.begin()), make_move_iterator(files.end()));
            }
            else if (filesystem::exists(path))
            {
                // Single file
                FileAttributes attr;
                attr.name = path.filename().string();
                set_dir(attr, path);
                fill_from_stat(attr, path);
                all_files.push_back(std::move(attr));
            }
        }
    }

    return all_files;
}

void FileScanner::sort_files(FileList &files, const Config &config) const
{
    if (files.empty())
        return;

    auto get_extension = [](const string &name) -> string
    {
        size_t dot = name.rfind('.');
        if (dot == string::npos || dot == name.size() - 1)
        {
            return {};
        }
        return name.substr(dot);
    };

    auto compare = [&config, &get_extension](const FileAttributes &a, const FileAttributes &b)
    {
        switch (config.sort_order)
        {
            case Config::SortOrder::Name:
                return a.name.compare(b.name) < 0;
            case Config::SortOrder::Size:
                return a.size < b.size;
            case Config::SortOrder::Time:
            {
                auto ta = a.date(config.date_field);
                auto tb = b.date(config.date_field);
                if (ta && tb)
                {
                    return *ta < *tb;
                }
            }
                return a.name.compare(b.name) < 0;
            case Config::SortOrder::Type:
            {
                // Sort by file extension (case-insensitive), then by name
                auto ext_a = get_extension(a.name);
                auto ext_b = get_extension(b.name);
                // Case-insensitive comparison, shorter extension comes first
                size_t min_len = min(ext_a.size(), ext_b.size());
                for (size_t i = 0; i < min_len; ++i)
                {
                    char ca = tolower(ext_a[i]);
                    char cb = tolower(ext_b[i]);
                    if (ca != cb)
                    {
                        return ca < cb;
                    }
                }
                // If one extension is shorter, it comes first
                if (ext_a.size() != ext_b.size())
                {
                    return ext_a.size() < ext_b.size();
                }
                // Extensions equal, fall back to name
                return a.name.compare(b.name) < 0;
            }
            default:
                return false;
        }
    };

    sort(files.begin(), files.end(), compare);

    if (config.reverse_sort)
    {
        reverse(files.begin(), files.end());
    }
}

FileScanner::FileList FileScanner::filter_files(const FileList &files, const Config &config) const
{
    FileList filtered;
    filtered.reserve(files.size());

    for (const auto &file : files)
    {
        if (config.show_directory_only && !file.is_directory())
        {
            continue;
        }
        filtered.push_back(file);
    }

    return filtered;
}

} // namespace dir
