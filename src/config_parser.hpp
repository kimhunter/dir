#pragma once

#include "config.hpp"
#include <algorithm>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace dir
{

// Configuration parser for command line arguments
class ConfigParser
{
  public:
    // args excludes the program name (i.e. argv[1..])
    static Config parse(std::span<char *> args);
    static void print_usage(const char *program_name);
};

} // namespace dir
