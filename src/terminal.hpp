#pragma once

#include <fcntl.h>
#include <format>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <termios.h>
#include <unistd.h>
struct Guard
{
    const int fd;
    explicit operator bool() const noexcept { return fd >= 0; }
    ~Guard() noexcept
    {
        if (fd >= 0)
            ::close(fd);
    }
};

namespace dir
{

// True when fd refers to an interactive terminal (not a pipe or file).
inline bool is_tty(int fd = STDOUT_FILENO) noexcept
{
    static const auto sTTYAvailable = static_cast<bool>(Guard{ ::open("/dev/tty", O_RDWR) });
    return sTTYAvailable && isatty(fd) == 1;
}

// RAII raw-mode terminal guard. Opens /dev/tty for both reading keys and
// writing UI. All interactive output should go through this object so that
// stdout remains clean for the shell wrapper to capture.
class Terminal
{
  public:
    Terminal() : _ttyGuard(::open("/dev/tty", O_RDWR))
    {
        if (!_ttyGuard)
            throw std::runtime_error("dir: cannot open /dev/tty");

        if (::tcgetattr(tty_fd_, &saved_) != 0)
        {
            throw std::runtime_error("dir: tcgetattr failed");
        }

        struct termios raw = saved_;
        ::cfmakeraw(&raw);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;

        if (::tcsetattr(tty_fd_, TCSAFLUSH, &raw) != 0)
        {
            throw std::runtime_error("dir: tcsetattr failed");
        }
    }

    ~Terminal() noexcept { ::tcsetattr(tty_fd_, TCSAFLUSH, &saved_); }

    Terminal(const Terminal &) = delete;
    Terminal &operator=(const Terminal &) = delete;

    int fd() const noexcept { return tty_fd_; }

    void write(std::string_view s) const
    {
        const char *p = s.data();
        std::size_t remaining = s.size();
        while (remaining > 0)
        {
            ssize_t n = ::write(tty_fd_, p, remaining);
            if (n <= 0)
                break;
#pragma clang unsafe_buffer_usage begin
            p += n;
#pragma clang unsafe_buffer_usage end
            remaining -= static_cast<std::size_t>(n);
        }
    }

    template <typename... Args> void print(std::format_string<Args...> fmt, Args &&...args)
    {
        write(std::format(fmt, std::forward<Args...>(args)...));
    }

    template <typename... Args> void println(std::format_string<Args...> fmt, Args &&...args)
    {
        print(fmt, std::forward<Args...>(args)...);
        write("\n");
    }

    struct KeyEvent
    {
        enum class Type
        {
            Up,
            Down,
            Enter,
            Escape,
            Cancel,
            Backspace,
            Char,
            Other
        };
        Type type;
        char ch = 0; // valid when type == Char
    };

    KeyEvent read_key() const
    {
        char c = 0;
        if (::read(tty_fd_, &c, 1) <= 0)
            return { KeyEvent::Type::Cancel };

        if (c == '\r' || c == '\n')
            return { KeyEvent::Type::Enter };
        if (c == ' ')
            return { KeyEvent::Type::Cancel }; // space cancels
        if (c == 3)
            return { KeyEvent::Type::Cancel }; // Ctrl+C
        if (c == '\x7f' || c == '\x08')
            return { KeyEvent::Type::Backspace };

        if (c == '\033')
        {
            struct pollfd pfd{ tty_fd_, POLLIN, 0 };
            int ready = ::poll(&pfd, 1, 50);
            if (ready <= 0)
                return { KeyEvent::Type::Escape }; // lone Esc

            char intro = 0;
            if (::read(tty_fd_, &intro, 1) <= 0)
                return { KeyEvent::Type::Escape };
            if (intro != '[')
                return { KeyEvent::Type::Escape }; // ESC + non-CSI

            // Read the full CSI sequence until the final byte (0x40–0x7E).
            // This prevents partial sequences from leaking into the next read.
            char final_byte = 0;
            for (;;)
            {
                if (::read(tty_fd_, &final_byte, 1) <= 0)
                    break;
                if (final_byte >= 0x40 && final_byte <= 0x7E)
                    break;
            }

            if (final_byte == 'A')
                return { KeyEvent::Type::Up };
            if (final_byte == 'B')
                return { KeyEvent::Type::Down };
            return { KeyEvent::Type::Other };
        }

        if (c >= 0x20 && c < 0x7f)
            return { KeyEvent::Type::Char, c };

        return { KeyEvent::Type::Other };
    }

  private:
    Guard _ttyGuard;

  private:
    const int tty_fd_ = _ttyGuard.fd;
    struct termios saved_{};
};

namespace ansi
{
constexpr std::string_view reset = "\033[0m";
constexpr std::string_view cyan = "\033[36m";
constexpr std::string_view bold = "\033[1m";
constexpr std::string_view clear_line = "\033[2K\r";
constexpr std::string_view red = "\033[31m";
constexpr std::string_view green = "\033[32m";
constexpr std::string_view yellow = "\033[33m";
constexpr std::string_view blue = "\033[34m";
constexpr std::string_view magenta = "\033[35m";
constexpr std::string_view white = "\033[37m";

inline std::string cursor_up(int n) { return std::format("\033[{}A", n); }
} // namespace ansi

} // namespace dir
