// Test runner. Usage: test_runner [substring-filter]
#include "test.hpp"
#include <exception>

int main(int argc, char *argv[])
{
    std::string filter = argc > 1 ? argv[1] : "";

    int ran = 0;
    std::vector<std::string> failed;

    for (const auto &t : test::registry())
    {
        if (!filter.empty() && t.name.find(filter) == std::string::npos)
        {
            continue;
        }

        std::cerr << "[ RUN  ] " << t.name << "\n";
        test::current_failures() = 0;
        try
        {
            t.fn();
        }
        catch (const std::exception &e)
        {
            test::report_failure(t.file.c_str(), 0, std::string("uncaught exception: ") + e.what());
        }
        catch (...)
        {
            test::report_failure(t.file.c_str(), 0, "uncaught non-standard exception");
        }

        ++ran;
        if (test::current_failures() == 0)
        {
            std::cerr << "[  OK  ] " << t.name << "\n";
        }
        else
        {
            std::cerr << "[ FAIL ] " << t.name << "\n";
            failed.push_back(t.name);
        }
    }

    std::cerr << "\n" << ran << " test(s) run, " << failed.size() << " failed\n";
    for (const auto &name : failed)
    {
        std::cerr << "  FAILED: " << name << "\n";
    }
    return failed.empty() ? 0 : 1;
}
