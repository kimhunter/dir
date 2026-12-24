#pragma once

#include "config.hpp"
#include <algorithm>
#include <format>
#include <optional>
#include <string_view>
#include <vector>

namespace dir {

// Configuration parser for command line arguments
class ConfigParser {
  public:
    static Config parse(int argc, char *argv[]);
    static void print_usage(const char *program_name);
};

} // namespace dir
