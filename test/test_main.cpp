// Test runner. Usage: test_runner [substring-filter]
#include "terminal.hpp"
#include "test.hpp"
#include <exception>
#include <span>
#include <string_view>

using namespace std::literals;

namespace
{
// Colors only when stderr (where results go) is a terminal.
const bool use_color = dir::is_tty(STDERR_FILENO);

// "[ label ]" with only the label colored.
std::string tag(std::string_view color, std::string_view label)
{
    if (!use_color)
        return std::format("[ {} ]", label);
    return std::format("[ {}{}{} ]", color, label, dir::ansi::reset);
}

const std::string run_tag = "[ RUN  ]";
const std::string ok_tag = tag(dir::ansi::green, " OK ");
const std::string fail_tag = tag(dir::ansi::red, "FAIL");
} // namespace

int main(int argc, char* argv[])
{
#pragma clang unsafe_buffer_usage begin
    const std::span<char*> args(argv + 1, size_t(argc - 1));
#pragma clang unsafe_buffer_usage end
    const auto filter_term = [&args] -> std::optional<std::string_view>
    {
        if (!args.empty())
        {
            if (const std::string_view term(args.front()); !term.empty())
                return term;
        }
        return std::nullopt;
    }();

    int ran = 0;
    std::vector<std::string> failed;

    for (const auto& t : test::registry())
    {
        if (filter_term && std::string_view(t.name).find(*filter_term) == std::string_view::npos)
            continue;

        std::cerr << run_tag << " " << t.name << "\n";
        test::current_failures() = 0;
        try
        {
            t.fn();
        }
        catch (const std::exception& e)
        {
            test::report_failure(std::string("uncaught exception: ") + e.what(), t.loc);
        }
        catch (...)
        {
            test::report_failure("uncaught non-standard exception", t.loc);
        }

        ++ran;
        if (test::current_failures() == 0)
        {
            std::cerr << ok_tag << " " << t.name << "\n";
        }
        else
        {
            std::cerr << fail_tag << " " << t.name << "\n";
            failed.push_back(t.name);
        }
    }

    std::cerr << "\n" << ran << " test(s) run, " << failed.size() << " failed\n";
    for (const auto& name : failed)
    {
        std::cerr << "  FAILED: " << name << "\n";
    }
    return failed.empty() ? 0 : 1;
}
