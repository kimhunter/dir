#pragma once

// Minimal header-only test framework (no third-party dependencies).
//
//   TEST(name) { CHECK(cond); CHECK_EQ(actual, expected); }
//
// Checks are non-fatal: a failing check is reported and the test continues.
// Tests self-register; test_main.cpp provides main() and runs them all.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <source_location>
#include <sstream>
#include <string>
#include <type_traits>
#include <unistd.h>
#include <vector>
#include <atomic>

namespace test
{


struct TestCase
{
    std::string name;
    std::source_location loc;
    std::function<void()> fn;
};

inline std::vector<TestCase> &registry()
{
    static std::vector<TestCase> tests;
    return tests;
}

// Failures recorded since the current test started
inline std::atomic_int &current_failures()
{
    static std::atomic_int n(0);
    return n;
}

struct Registrar
{
    Registrar(const char *name, void (*fn)(), std::source_location loc = std::source_location::current())
    {
        registry().push_back({ name, loc, fn });
    }
};

template <typename T> std::string show(const T &value)
{
    if constexpr (requires(std::ostream &os) { os << value; })
    {
        std::ostringstream oss;
        oss << value;
        return oss.str();
    }
    else if constexpr (std::is_enum_v<T>)
    {
        return std::to_string(static_cast<long long>(static_cast<std::underlying_type_t<T>>(value)));
    }
    else
    {
        return "<unprintable>";
    }
}

inline void report_failure(const std::string &message, std::source_location loc = std::source_location::current())
{
    ++current_failures();
    std::cerr << "    " << loc.file_name() << ":" << loc.line() << ": " << message << "\n";
}

template <typename A, typename B>
void check_eq(const A &a, const B &b, const char *ea, const char *eb,
              std::source_location loc = std::source_location::current())
{
    if (!(a == b))
    {
        report_failure(std::string("CHECK_EQ(") + ea + ", " + eb + ")\n      actual:   \"" + show(a) +
                           "\"\n      expected: \"" + show(b) + "\"",
                       loc);
    }
}

// Redirects stdout (fd 1) into a temp file for the lifetime of the object.
// Works for printf, std::print/println and std::cout alike.
class CaptureStdout
{
  public:
    CaptureStdout()
    {
        std::cout.flush();
        std::fflush(stdout);

        file_ = std::tmpfile();
        if (!file_)
        {
            throw std::system_error(errno, std::generic_category(), "tmpfile");
        }

        saved_fd_ = ::dup(STDOUT_FILENO);
        if (saved_fd_ == -1 || ::dup2(::fileno(file_), STDOUT_FILENO) == -1)
        {
            const int err = errno;
            if (saved_fd_ != -1)
            {
                ::close(saved_fd_);
            }
            std::fclose(file_);
            throw std::system_error(err, std::generic_category(), "redirect stdout");
        }
    }
    static std::string read_all(std::FILE *f)
    {
        std::string out;
        std::rewind(f);
        for (int c = std::fgetc(f); c != EOF; c = std::fgetc(f))
            out.push_back(static_cast<char>(c));
        return out;
    }

    // Stop capturing and return everything written so far.
    std::string finish()
    {
        if (!file_)
        {
            return result_;
        }
        std::cout.flush();
        std::fflush(stdout);
        ::dup2(saved_fd_, STDOUT_FILENO);
        ::close(saved_fd_);

        result_ = read_all(file_);
        std::fclose(file_);
        file_ = nullptr;
        return result_;
    }

    ~CaptureStdout() { finish(); }

    CaptureStdout(const CaptureStdout &) = delete;
    CaptureStdout &operator=(const CaptureStdout &) = delete;

  private:
    int saved_fd_ = -1;
    std::FILE *file_ = nullptr;
    std::string result_;
};

// Unique temporary directory, removed recursively on destruction.
class TempDir
{
  public:
    TempDir()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "dir_test_XXXXXX").string();
        if (::mkdtemp(pattern.data()) == nullptr)
        {
            throw std::runtime_error("mkdtemp failed");
        }
        path_ = std::filesystem::canonical(pattern);
    }

    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;

    const std::filesystem::path &path() const { return path_; }

    // Create a file (and any parent directories) with the given contents.
    std::filesystem::path write(const std::string &relative, const std::string &contents = "") const
    {
        auto p = path_ / relative;
        std::filesystem::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary) << contents;
        return p;
    }

    std::filesystem::path mkdir(const std::string &relative) const
    {
        auto p = path_ / relative;
        std::filesystem::create_directories(p);
        return p;
    }

  private:
    std::filesystem::path path_;
};

} // namespace test

#define TEST_CONCAT_(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT_(a, b)

#define TEST(name)                                                                                                     \
    static void TEST_CONCAT(test_, name)();                                                                            \
    static ::test::Registrar TEST_CONCAT(registrar_, name){ #name, TEST_CONCAT(test_, name) };                         \
    static void TEST_CONCAT(test_, name)()

#define CHECK(expr)                                                                                                    \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(expr))                                                                                                   \
            ::test::report_failure("CHECK(" #expr ")");                                                                \
    } while (0)

#define CHECK_EQ(actual, expected) ::test::check_eq((actual), (expected), #actual, #expected)
