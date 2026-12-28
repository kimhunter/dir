#include "config_parser.hpp"
#include "test.hpp"

using namespace dir;

// Holds the arguments (without the program name) and parses them.
struct Args
{
    std::vector<std::string_view> args;
    std::string error;

    Args(std::initializer_list<std::string_view> list) : args(list) {}

    Config parse() { return ConfigParser::parse(args, error); }
};

TEST(parser_no_args_gives_defaults)
{
    Config c = Args{}.parse();
    CHECK(c.show_long_format);
    CHECK(c.show_all);
    CHECK(c.show_group);
    CHECK(!c.show_numeric_ids);
    CHECK(c.use_colors);
    CHECK(!c.has_paths());
    CHECK_EQ(c.sort_order, Config::SortOrder::Name);
}

TEST(parser_long_options)
{
    CHECK(Args{ "--float" }.parse().show_float_size);
    CHECK(Args{ "--long-date" }.parse().show_long_date);
    CHECK(!Args{ "--no-group" }.parse().show_group);
    CHECK(!Args{ "--no-color" }.parse().use_colors);
}

TEST(parser_sort_options)
{
    CHECK_EQ(Args{ "--sort=size" }.parse().sort_order, Config::SortOrder::Size);
    CHECK_EQ(Args{ "--sort=time" }.parse().sort_order, Config::SortOrder::Time);
    CHECK_EQ(Args{ "--sort=name" }.parse().sort_order, Config::SortOrder::Name);
    CHECK_EQ(Args{ "-S" }.parse().sort_order, Config::SortOrder::Size);
    CHECK_EQ(Args{ "-t" }.parse().sort_order, Config::SortOrder::Time);
}

TEST(parser_reverse)
{
    CHECK(Args{ "-r" }.parse().reverse_sort);
    CHECK(Args{ "--reverse" }.parse().reverse_sort);
    CHECK(!Args{}.parse().reverse_sort);
}

TEST(parser_combined_short_flags)
{
    Config c = Args{ "-dr" }.parse();
    CHECK(c.show_directory_only);
    CHECK(c.reverse_sort);
}

TEST(parser_numeric_flag_sets_numeric_ids)
{
    Config c = Args{ "-n" }.parse();
    CHECK(c.show_numeric_ids);
    CHECK(c.show_group); // the group column stays visible, just numeric
}

TEST(parser_collects_paths_in_order)
{
    Config c = Args{ "/tmp", "--no-color", "/usr" }.parse();
    CHECK(c.has_paths());
    CHECK_EQ(c.paths.size(), size_t{ 2 });
    CHECK_EQ(c.paths.at(0), "/tmp");
    CHECK_EQ(c.paths.at(1), "/usr");
    CHECK(!c.use_colors);
}

TEST(parser_date_option)
{
    CHECK_EQ(Args{}.parse().date_field, DateField::Modified);
    CHECK_EQ(Args{ "--date=m" }.parse().date_field, DateField::Modified);
    CHECK_EQ(Args{ "--date=c" }.parse().date_field, DateField::Created);
    CHECK_EQ(Args{ "--date=a" }.parse().date_field, DateField::Accessed);
    CHECK_EQ(Args{ "--date=created" }.parse().date_field, DateField::Created);
}

TEST(parser_date_option_invalid_sets_error)
{
    Args a{ "--date=a", "--date=zzz" };
    auto c = a.parse();
    CHECK(!a.error.empty());
    CHECK(a.error.find("invalid --date value") != std::string::npos);
    CHECK(a.error.find("zzz") != std::string::npos);
    // Parsing stops at the error: later args are not processed
    CHECK_EQ(c.date_field, DateField::Accessed);
}

TEST(parser_sort_option_invalid_sets_error)
{
    Args a{ "--sort=zzz", "--reverse" };
    auto c = a.parse();
    CHECK(!a.error.empty());
    CHECK(a.error.find("invalid --sort value") != std::string::npos);
    CHECK(a.error.find("zzz") != std::string::npos);
    CHECK(!c.reverse_sort);
}

TEST(parser_valid_options_leave_error_empty)
{
    Args a{ "--sort=name", "--date=c", "/tmp" };
    a.parse();
    CHECK(a.error.empty());
}

TEST(parser_F_enables_full_paths)
{
    CHECK(!Args{}.parse().show_full_path);
    CHECK(Args{ { "-F" } }.parse().show_full_path);
}

TEST(parser_A_hides_dot_entries_but_keeps_hidden_files)
{
    CHECK(Args{}.parse().show_dot_entries);
    Config c = Args{ { "-A" } }.parse();
    CHECK(c.show_all);
    CHECK(!c.show_dot_entries);
    Config both = Args{ "-A", "-a" }.parse(); // last one wins
    CHECK(both.show_dot_entries);
}

TEST(parser_json_flag)
{
    CHECK(!Args{}.parse().output_json);
    CHECK(Args{ "--json" }.parse().output_json);
}

TEST(parser_short_flag)
{
    CHECK(!Args{}.parse().short_names);
    CHECK(Args{ "--short" }.parse().short_names);
}

TEST(parser_i_enables_inode_column)
{
    CHECK(!Args{}.parse().show_inode);
    CHECK(Args{ "-i" }.parse().show_inode);
}

TEST(parser_sort_by_extension)
{
    CHECK_EQ(Args{ "--sort=extension" }.parse().sort_order, Config::SortOrder::Type);
    CHECK_EQ(Args{ "-x" }.parse().sort_order, Config::SortOrder::Type);
}

// An invalid --sort value reports nullopt from the parser and leaves the
// config's sort order untouched by the full parse
TEST(parser_sort_option_invalid)
{
    const auto c = Args{ "--sort=size", "--sort=bogus" }.parse();
    CHECK_EQ(c.sort_order, Config::SortOrder::Size);
}

TEST(parser_U_sorts_by_time) { CHECK_EQ(Args{ "-U" }.parse().sort_order, Config::SortOrder::Time); }

TEST(parser_f_shows_everything_unsorted)
{
    Config c = Args{ "-A", "-f" }.parse(); // -f implies -a, so . and .. come back
    CHECK(c.show_all);
    CHECK(c.show_dot_entries);
    CHECK_EQ(c.sort_order, Config::SortOrder::None);
}

// -l, -g, -h, -s, -G only switch their feature on
TEST(parser_feature_flags)
{
    CHECK(Args{ "-l" }.parse().show_long_format);
    CHECK(Args{ "-g" }.parse().show_group);
    CHECK(Args{ "-h" }.parse().show_human_readable);
    CHECK(Args{ "-s" }.parse().show_total_size);
    CHECK(Args{ "-G" }.parse().show_classified);
}

// -g and -n are independent: -g keeps the group column on, -n makes ids numeric
TEST(parser_flags_apply_in_order)
{
    Config g_after_n = Args{ "-n", "-g" }.parse();
    Config n_after_g = Args{ "-g", "-n" }.parse();
    CHECK(g_after_n.show_numeric_ids);
    CHECK(g_after_n.show_group);
    CHECK(n_after_g.show_numeric_ids);
    CHECK(n_after_g.show_group);

    Config c = Args{ "-lhgs" }.parse();
    CHECK(c.show_long_format);
    CHECK(c.show_human_readable);
    CHECK(c.show_group);
    CHECK(c.show_total_size);
}

// Accepted for ls compatibility but change nothing
TEST(parser_compatibility_flags_are_ignored)
{
    const Config defaults{};
    for (const char* flag : { "-C", "-1", "-b", "-B", "-p", "-L", "-H", "-k", "-Z", "-CbBpLHk1Z" })
    {
        Config c = Args{ flag }.parse();
        CHECK_EQ(c.show_long_format, defaults.show_long_format);
        CHECK_EQ(c.show_all, defaults.show_all);
        CHECK_EQ(c.show_dot_entries, defaults.show_dot_entries);
        CHECK_EQ(c.show_group, defaults.show_group);
        CHECK_EQ(c.show_numeric_ids, defaults.show_numeric_ids);
        CHECK_EQ(c.show_human_readable, defaults.show_human_readable);
        CHECK_EQ(c.show_directory_only, defaults.show_directory_only);
        CHECK_EQ(c.show_full_path, defaults.show_full_path);
        CHECK_EQ(c.reverse_sort, defaults.reverse_sort);
        CHECK_EQ(c.sort_order, defaults.sort_order);
        CHECK(!c.has_paths());
    }
}

TEST(parser_date_long_names)
{
    CHECK_EQ(Args{ "--date=modified" }.parse().date_field, DateField::Modified);
    CHECK_EQ(Args{ "--date=created" }.parse().date_field, DateField::Created);
    CHECK_EQ(Args{ "--date=accessed" }.parse().date_field, DateField::Accessed);
}

// "-" alone and unknown long options are not flags: they are treated as paths
TEST(parser_lone_dash_and_unknown_long_option_are_paths)
{
    Config c = Args{ "-", "--bogus" }.parse();
    CHECK_EQ(c.paths.size(), size_t{ 2 });
    if (c.paths.size() != 2)
        return;
    CHECK_EQ(c.paths.at(0), "-");
    CHECK_EQ(c.paths.at(1), "--bogus");
}

TEST(parser_help_flag)
{
    CHECK(!Args{}.parse().show_help);
    CHECK(Args{ "--help" }.parse().show_help);

    // --help wins over paths and other options, and is not taken as a path
    Config with_path = Args{ "--help", "/tmp" }.parse();
    Config path_first = Args{ "/tmp", "--help" }.parse();
    Config with_d = Args{ "-d", "--help" }.parse();
    CHECK(with_path.show_help);
    CHECK(path_first.show_help);
    CHECK(with_d.show_help);
    CHECK_EQ(path_first.paths.size(), size_t{ 1 });
}

// A lone -h asks for help; as a flag among others, or with paths, it is human-readable sizes
TEST(parser_lone_h_is_help_otherwise_human_readable)
{
    Config lone = Args{ "-h" }.parse();
    CHECK(lone.show_help);
    CHECK(lone.show_human_readable);

    Config combined = Args{ "-lah" }.parse();
    Config path_after = Args{ "-h", "/tmp" }.parse();
    Config path_before = Args{ "/tmp", "-h" }.parse();
    Config d_after = Args{ "-h", "-d" }.parse();
    Config d_before = Args{ "-d", "-h" }.parse();
    CHECK(!combined.show_help);
    CHECK(!path_after.show_help);
    CHECK(!path_before.show_help);
    CHECK(!d_after.show_help);
    CHECK(!d_before.show_help);
}

// "--" ends option parsing: what follows is a path even if it looks like an option
TEST(parser_double_dash_makes_the_rest_paths)
{
    Config c = Args{ "--", "-a", "--help", "-h", "-S", "--json" }.parse();
    CHECK_EQ(c.paths.size(), size_t{ 5 });
    if (c.paths.size() != 5)
        return;
    CHECK_EQ(c.paths.at(0), "-a");
    CHECK_EQ(c.paths.at(1), "--help");
    CHECK_EQ(c.paths.at(2), "-h");
    CHECK_EQ(c.paths.at(3), "-S");
    CHECK_EQ(c.paths.at(4), "--json");
    CHECK(!c.show_help);
    CHECK(!c.output_json);
    CHECK_EQ(c.sort_order, Config::SortOrder::Name);
}

TEST(parser_double_dash_keeps_earlier_options_and_only_the_first_counts)
{
    Config c = Args{ "-S", "/tmp", "--", "--", "-x" }.parse();
    CHECK_EQ(c.sort_order, Config::SortOrder::Size); // before "--": still an option
    CHECK_EQ(c.paths.size(), size_t{ 3 });
    if (c.paths.size() != 3)
        return;
    CHECK_EQ(c.paths.at(0), "/tmp");
    CHECK_EQ(c.paths.at(1), "--"); // a second "--" is just a path
    CHECK_EQ(c.paths.at(2), "-x");
}

TEST(parser_double_dash_alone_adds_no_path) { CHECK(!Args{ "--" }.parse().has_paths()); }

TEST(parser_lone_h_before_double_dash_still_asks_for_help)
{
    Config help = Args{ "-h", "--" }.parse();
    Config path = Args{ "--", "-h" }.parse();
    CHECK(help.show_help);
    CHECK(!path.show_help);
}
