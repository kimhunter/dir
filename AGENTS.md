# dir - A Modern C++23 Alternative to ls

## Overview
`dir` is a pure C++23 implementation of the `ls` command with `ls -lah` as the default behavior.

## Key Features
- Long format output (`-l` default)
- All files including hidden (`-a` default)
- Human-readable file sizes (`-h` default)
- Color support for file types
- ISO8601 date format option (`--long-date`)
- Inode display (`-i` default)
- Group/owner information (`-g` default)

## Project Structure
```
dir/
├── Makefile
├── AGENTS.md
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
## Committing
- Use `make format` before staging

## Future Enhancements
- Add more CLI options
- Support for sorting options
- Recursive directory listing
- File type filtering
