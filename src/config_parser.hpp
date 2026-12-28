#pragma once

#include "config.hpp"
#include <algorithm>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dir
{

// Configuration parser for command line arguments
class ConfigParser
{
  public:
    // args excludes the program name (i.e. argv[1..]). On a usage error (e.g.
    // --sort=bogus), sets error to the message for stderr, stops parsing and
    // returns the config parsed so far; check error before using the result.
    static Config parse(const std::vector<std::string_view>& args, std::string& error);
    static void print_usage(const char* program_name);

  private:
    // Parse --sort=VALUE and return the SortOrder, or nullopt for invalid values
    static std::optional<Config::SortOrder> parse_sort_option(std::string_view value);
};

} // namespace dir
