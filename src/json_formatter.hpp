#pragma once

#include "config.hpp"
#include <string>
#include <vector>

namespace dir
{

// Pretty-printed JSON output: a top-level array with one object per entry.
// Sizes are raw bytes, dates are UTC ISO8601 strings plus a *_unix_ms integer twin, invalid UTF-8 in names becomes
// U+FFFD.
class JsonFormatter
{
  public:
    // Build the whole document (ends with a newline)
    static std::string to_json(const std::vector<FileAttributes> &files);

    // Print the document to stdout
    static void format(const std::vector<FileAttributes> &files);
};

} // namespace dir
