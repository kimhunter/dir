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

// One printable string per field of a listing row. Empty means "not shown".
struct RowFields
{
    std::string inode;
    std::string perms;
    std::string nlinks;
    std::string owner;
    std::string group;
    std::string size;
    std::string date;
    std::string name; // colored, with suffix / symlink target
};

// Color manager for file classification
class ColorManager
{
  public:
    using ColorMap = std::vector<std::pair<FileType, std::string_view>>;

    static ColorManager& instance();

    std::string_view get_color(FileType type) const;
    // `classified` is Config::show_classified (-G): regular files are then
    // colored by their exec bit (red) or extension (green), every other type
    // keeps its type color
    std::string_view get_color(const FileAttributes& file, bool classified) const;
    std::string_view get_color(const std::string& name) const;
};

// Output formatter
class OutputFormatter
{
  public:
    OutputFormatter() = default;

    void format(const std::vector<FileAttributes>& files, const Config& config);
    static void print_error(const std::string& path, const std::string& error);

  private:
    static std::string build_name(const FileAttributes& file, const Config& config, bool with_link_target);
    static RowFields build_fields(const FileAttributes& file, const Config& config, std::time_t now);
    static std::string render_line(const RowFields& f, const Config& config, const ColWidths& w);
    static ColWidths compute_widths(const std::vector<RowFields>& rows);
};

} // namespace dir
