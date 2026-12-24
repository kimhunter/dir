#include "config_parser.hpp"
#include "test.hpp"

using namespace dir;

// Builds a argc/argv pair; argv[0] is the program name.
struct Args
{
    std::vector<std::string> storage;
    std::vector<char *> ptrs;

    Args(std::initializer_list<std::string> args) : storage{ "dir" }
    {
        storage.insert(storage.end(), args.begin(), args.end());
        for (auto &s : storage)
        {
            ptrs.push_back(s.data());
        }
    }

    Config parse() { return ConfigParser::parse(static_cast<int>(ptrs.size()), ptrs.data()); }
};

TEST(parser_no_args_gives_defaults)
{
    Config c = Args{}.parse();
    CHECK(c.show_long_format);
    CHECK(c.show_all);
    CHECK(c.show_group);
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

TEST(parser_numeric_flag_disables_group_names) { CHECK(!Args{ "-n" }.parse().show_group); }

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

TEST(parser_date_option_invalid_keeps_previous)
{
    CHECK_EQ((Args{ "--date=a", "--date=zzz" }.parse().date_field), DateField::Accessed);
}
