#include "file_scanner.hpp"
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <format>

using namespace std;

namespace dir
{

// Helper: populate a FileAttributes from lstat
static void fill_from_stat(FileAttributes &attr, const std::filesystem::path &path)
{
    error_code ec;
    auto status = filesystem::status(path, ec);
    if (ec)
        return;

    attr.type = detail::classify_file(status);
    attr.size = filesystem::file_size(path, ec);
    if (ec)
        attr.size = 0;
    attr.permissions = detail::get_permissions(status.permissions());

    struct stat st{};
    if (::lstat(path.c_str(), &st) == 0)
    {
        attr.nlinks = st.st_nlink;
        attr.uid = st.st_uid;
        attr.gid = st.st_gid;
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
    }

    if (attr.uid >= 0)
    {
        auto owner = getpwuid(attr.uid);
        if (owner)
        {
            attr.owner_name = owner->pw_name;
        }
    }
    if (attr.gid >= 0)
    {
        auto group = getgrgid(attr.gid);
        if (group)
        {
            attr.group_name = group->gr_name;
        }
    }
}

FileScanner::FileList FileScanner::scan_directory(const filesystem::path &dir_path, bool show_all)
{
    FileList files;

    auto dir = filesystem::directory_iterator{ dir_path, filesystem::directory_options::skip_permission_denied };

    for (const auto &entry : dir)
    {
        if (!show_all && entry.path().filename().string().starts_with('.'))
        {
            continue;
        }

        FileAttributes attr;
        fill_from_stat(attr, entry.path());
        attr.name = entry.path().filename().string();

        files.push_back(std::move(attr));
    }

    // Always add . and .. entries
    error_code ec;
    if (filesystem::is_directory(dir_path, ec))
    {
        FileAttributes dot;
        dot.name = ".";
        fill_from_stat(dot, dir_path);
        files.push_back(std::move(dot));

        // .. entry: try to get parent
        filesystem::path parent = dir_path.parent_path();
        if (parent.empty())
            parent = "/";
        FileAttributes dotdot;
        dotdot.name = "..";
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
            attr.name = dir_path.filename().string();
            if (attr.name.empty())
                attr.name = "/"; // root path: filename() returns ""
            fill_from_stat(attr, dir_path);
            all_files.push_back(std::move(attr));
        }
        else
        {
            all_files = scan_directory(dir_path, config.show_all);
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
                fill_from_stat(attr, path);
                all_files.push_back(std::move(attr));
            }
            else if (filesystem::is_directory(path))
            {
                auto files = scan_directory(path, config.show_all);
                all_files.insert(all_files.end(), make_move_iterator(files.begin()), make_move_iterator(files.end()));
            }
            else if (filesystem::exists(path))
            {
                // Single file
                FileAttributes attr;
                attr.name = path.filename().string();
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

    auto compare = [&config](const FileAttributes &a, const FileAttributes &b)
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
                return static_cast<int>(a.type) < static_cast<int>(b.type);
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
