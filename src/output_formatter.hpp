#pragma once

#include "config.hpp"
#include "file_scanner.hpp"
#include "terminal.hpp"
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace dir
{

// Dynamic column widths for alignment - computed from actual file data
struct ColWidths
{
    unsigned int inode = 2;
    unsigned int nlinks = 1;
    unsigned int owner = 4;
    unsigned int group = 4;
    unsigned int size = 3;
};

// Color manager for file classification
class ColorManager
{
  public:
    using ColorMap = std::vector<std::pair<FileType, std::string_view>>;

    static ColorManager &instance();

    std::string_view get_color(FileType type) const;
    std::string_view get_color(const FileAttributes &file) const;
    std::string_view get_color(const std::string &name) const;
};

// Output formatter
class OutputFormatter
{
  public:
    OutputFormatter() = default;

    void format(const std::vector<FileAttributes> &files, const Config &config);
    void print_file(const FileAttributes &file, const Config &config, const ColWidths &w);
    void print_directory(const std::string &dir_name, const Config &config);
    void print_error(const std::string &path, const std::string &error);

  private:
    static ColWidths compute_widths(const std::vector<FileAttributes> &files, const Config &config);
};

} // namespace dir
