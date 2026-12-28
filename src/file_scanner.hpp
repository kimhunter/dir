#pragma once

#include "config.hpp"
#include "name_cache.hpp"
#include <filesystem>
#include <grp.h>
#include <memory>
#include <optional>
#include <pwd.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace dir
{

namespace detail
{
// Fill owner_name / group_name from uid / gid; either stays unset when the id is negative or
// unknown
void resolve_owner_and_group(FileAttributes& attr);
} // namespace detail

// Efficient file scanner that reads all attributes in a single syscall
class FileScanner
{
  public:
    using FileList = std::vector<FileAttributes>;
    // (path, message) for each command-line path scan_paths could not stat
    using ErrorList = std::vector<std::pair<std::string, std::string>>;

    FileScanner() = default;

    // Scan a single directory
    FileList scan_directory(const std::filesystem::path& dir_path, bool show_all, bool show_dot_entries = true);

    // Scan multiple directories
    FileList scan_paths(const Config& config);

    // Sort files based on config
    void sort_files(FileList& files, const Config& config) const;

    // Filter files based on config
    FileList filter_files(const FileList& files, const Config& config) const;

    // Errors recorded by the most recent scan_paths call
    const ErrorList& errors() const { return errors_; }

  private:
    ErrorList errors_;
};

} // namespace dir
