#include "file_scanner.hpp"
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <format>

using namespace std;

namespace dir
{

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
        attr.name = entry.path().filename().string();

        // Get file status
        error_code ec;
        auto status = filesystem::status(entry.path(), ec);
        if (ec)
            continue;

        attr.type = detail::classify_file(status);
        attr.size = filesystem::file_size(entry.path(), ec);
        attr.permissions = detail::get_permissions(status.permissions());

        // Get inode and extended attributes using lstat for symlink support
        struct stat st{};
        if (::lstat(entry.path().c_str(), &st) == 0)
        {
            attr.nlinks = st.st_nlink;
            attr.uid = st.st_uid;
            attr.gid = st.st_gid;
            attr.inode = st.st_ino;
            attr.access_time = st.st_atime;
            attr.modify_time = st.st_mtime;
            attr.change_time = st.st_ctime;
        }

        // Try to get owner/group names (lazy, optional)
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

        files.push_back(std::move(attr));
    }

    return files;
}

FileScanner::FileList FileScanner::scan_paths(const Config &config)
{
    FileList all_files;

    if (config.paths.empty())
    {
        // Default to current directory
        all_files = scan_directory(".", config.show_all);
    }
    else
    {
        for (const auto &path_str : config.paths)
        {
            auto path = filesystem::path(path_str);

            if (filesystem::is_directory(path))
            {
                auto files = scan_directory(path, config.show_all);
                all_files.insert(all_files.end(), make_move_iterator(files.begin()), make_move_iterator(files.end()));
            }
            else if (filesystem::exists(path))
            {
                // Single file
                FileAttributes attr;
                attr.name = path.filename().string();

                error_code ec;
                auto status = filesystem::status(path, ec);
                if (!ec)
                {
                    attr.type = detail::classify_file(status);
                    attr.size = filesystem::file_size(path, ec);
                    attr.permissions = detail::get_permissions(status.permissions());

                    struct stat st{};
                    if (::lstat(path.c_str(), &st) == 0)
                    {
                        attr.nlinks = st.st_nlink;
                        attr.uid = st.st_uid;
                        attr.gid = st.st_gid;
                        attr.inode = st.st_ino;
                        attr.access_time = st.st_atime;
                        attr.modify_time = st.st_mtime;
                        attr.change_time = st.st_ctime;
                    }

                    if (attr.uid >= 0)
                    {
                        auto owner = getpwuid(attr.uid);
                        if (owner)
                            attr.owner_name = owner->pw_name;
                    }
                    if (attr.gid >= 0)
                    {
                        auto group = getgrgid(attr.gid);
                        if (group)
                            attr.group_name = group->gr_name;
                    }
                }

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
                if (a.modify_time && b.modify_time)
                {
                    return a.modify_time.value() < b.modify_time.value();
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
