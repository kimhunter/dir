# dir - A Modern C++23 Alternative to ls

## Overview
`dir` is a pure C++23 implementation of the `ls` command with `ls -lah` as the default behavior.

## Key Features
- Long format output (`-l` default)
- All files including hidden (`-a` default)
- Human-readable file sizes (`-h` default)
- Color support for file types
- `--date=[c|m|a]` selects created/modified/accessed time for the date column and time sorting
- ISO8601 date format option (`--long-date`)
- `-F` prints full (absolute) paths instead of names; `.` and `..` are resolved too. Entries share one `shared_ptr<const path>` directory (`FileAttributes::dir`); `..` gets its own copy with the last component removed
- Inode display (`-i` default)
- Group/owner information (`-g` default)

## Project Structure
```
dir/
├── Makefile
├── AGENTS.md
├── test/
│   ├── test.hpp                 (minimal header-only framework: TEST, CHECK, CHECK_EQ, CaptureStdout, TempDir)
│   ├── test_main.cpp            (runner; optional substring filter argument)
│   └── test_*.cpp               (one file per module)
└── src/
    ├── config.hpp
    ├── config.cpp
    ├── config_parser.hpp
    ├── config_parser.cpp
    ├── file_scanner.hpp
    ├── file_scanner.cpp
    ├── output_formatter.hpp
    ├── output_formatter.cpp
    ├── terminal.hpp (reused from pathselect)
    └── main.cpp
```

## Design Decisions

### Namespace Organization
- All project code uses `dir::` namespace
- Reused `terminal.hpp` from `/Users/kim/src/pathselect/` with namespace change
- Terminal output goes to `/dev/tty` for interactive use

### C++23 Features
- `std::format` for formatted output
- `std::filesystem` for path operations
- `std::optional` for optional values
- `std::print` for simple output
- `using namespace std;` where appropriate

### Default Behavior
Default is `ls -lah`:
- `show_long_format = true`
- `show_all = true`
- `show_human_readable = true`
- `show_inode = true`
- `show_group = true`
- `show_total_size = true`
- `use_colors = true`

### Color Scheme
- Directories: cyan
- Executables: green
- Symlinks: magenta
- Regular files: white

### File Attributes
- Uses `lstat()` for inode and extended attributes
- Handles symlinks correctly
- Lazy owner/group name resolution

## Build & Run
```bash
cd /Users/kim/src/dir
make
./dir
./dir /path/to/dir
./dir --help
```
## Testing
```bash
make test                    # builds test_runner from test/*.cpp + src objects (minus main.o), runs it
make test FILTER=formatter   # run only tests whose name contains "formatter"
```
- No third-party framework; `test/test.hpp` is a small roll-your-own one. Add a `TEST(name) { CHECK_EQ(a, b); }` to any `test/test_*.cpp` (new files are picked up automatically).
- Tests link the same `src/*.o` objects as `dir`, so `src/main.cpp` must keep `main()` and nothing else testable.
- `OutputFormatter` output is tested via `test::CaptureStdout`; filesystem tests use `test::TempDir`.

## Committing
- Use `make format` before staging

## Future Enhancements
- Add more CLI options
- Support for sorting options
- Recursive directory listing
- File type filtering
