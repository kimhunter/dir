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
- `-F` prints full (absolute) paths instead of names; `.` and `..` are resolved too
- `-A` like `-a` but without `.` and `..` (`show_dot_entries = false`); last of `-a`/`-A` wins
- `--short` prints only names, one per line: no total line, columns or symlink `-> target`. Honours `-F`, `-A`/`-a`, `-d`, sorting, `--reverse` and colors (and keeps the `/` suffix on directories). Built by `OutputFormatter::build_name`, shared with the long format
- `--json` pretty-printed JSON array, one object per entry (see JSON Output)
- Inode display (`-i`, off by default)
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
    ├── json_formatter.hpp
    ├── json_formatter.cpp
    ├── name_cache.hpp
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
- `show_inode = false` (opt in with `-i`)
- `show_group = true`
- `show_total_size = true`
- `use_colors = true`

### Color Scheme
- Directories: cyan
- Symlinks/sockets/FIFOs: magenta
- Block/char devices: cyan
- Executable regular files (any `x` bit): red — distinct from executable directories, which stay cyan; outweighs the extension rule
- Non-executable regular files with a known extension (`sh`, `bash`, `zsh`, `c`, `cpp`, `h`, `o`, `a`, `bin`, `exe`): green — the `-G` classification (`show_classified`, on by default); the list is hardcoded in `ColorManager::get_color(name)`
- Other regular files: white

### File Attributes
- Uses `lstat()` for inode and extended attributes, and `symlink_status` for the type (symlinks are never followed, so they report as symlinks with a target)
- Handles symlinks correctly
- Lazy owner/group name resolution

### Paths (`-F`)
- `FileAttributes::dir` is a `shared_ptr<const std::filesystem::path>`: the absolute, lexically normalized (symlinks not resolved) directory, allocated once per listing and shared by every entry in it
- `FileAttributes` never concatenates; joining dir + name happens at format time via `detail::append_full_path(out, file)`, appending straight into the output string
- `.` shares the listing's `dir`. `..` gets its own new `shared_ptr` holding a copy of the directory with the last component removed
- For `.`, `..` and a root `/` (from `-d`), `dir` is the entry's own path, so only `dir` is appended
- `Config::show_full_path` is what `-F` sets; the sort order still uses the plain name

### JSON Output (`--json`)
- `JsonFormatter::to_json(files)` returns the document (testable); `format(files)` prints it. `main()` picks it over `OutputFormatter` when `Config::output_json` is set
- Top level is an array (`[]` when empty); fields per entry: `name`, `path`, `type`, `size` (raw bytes), `mode`, `links`, `inode`, `uid`, `gid`, `owner`, `group`, the four dates, and `target` for symlinks only
- Unavailable values (owner name, negative uid/gid, missing dates) are `null`
- Dates: `modified`, `created`, `accessed`, `changed` as UTC ISO8601 strings, each followed by a `<name>_unix_ms` integer. Timestamps only have one-second resolution, so the ms values are multiples of 1000
- Strings are escaped; invalid UTF-8 bytes become `\ufffd`
- `-l`, `-h`, colors, `-F` and `--date` do not affect JSON (`path` is always absolute); `-a`/`-A`, `-d` and sorting do apply
- JSON is hand-written, no third-party library. Tests use `to_json` and compare exact strings (use epoch 0 for dates to stay timezone independent)

## Build & Run
Always use -j5 with make as it now takes a while to compile.
```bash
# from the project root
make -j5
./dir
./dir /path/to/dir
./dir --help
```
## Testing

Tests should be run after every change.

```bash
make -j5 test                    # builds test_runner from test/*.cpp + src objects (minus main.o), runs it
make -j5 test FILTER=formatter   # run only tests whose name contains "formatter"
```
- No third-party framework; `test/test.hpp` is a small roll-your-own one. Add a `TEST(name) { CHECK_EQ(a, b); }` to any `test/test_*.cpp` (new files are picked up automatically).
- Tests link the same `src/*.o` objects as `dir`, so `src/main.cpp` must keep `main()` and nothing else testable.
- `OutputFormatter` output is tested via `test::CaptureStdout`; filesystem tests use `test::TempDir`.
- Pitfall: `CHECK(...)` is a macro, so a braced list with commas inside it breaks the build; hoist it into a variable. For the `Args` test helper, `Args{ "-A", "-a" }` is two arguments, but `Args{ { "-A", "-a" } }` is read as a single `string_view` built from an iterator pair.

### Coverage
```bash
make -j5 coverage                 # llvm-cov terminal report for src/ (main.cpp excluded)
make -j5 coverage FILTER=json     # coverage from a subset of tests
make -j5 coverage-html            # HTML report in cov/html, opened in the browser (NO_OPEN=1 to skip)
```
- Built in a separate `cov/` tree (`-O0`, `-fprofile-instr-generate -fcoverage-mapping`), so `dir` and `test_runner` stay uninstrumented. `cov/` is git-ignored and removed by `make clean`.
- `NO_COVERAGE` (config.hpp, trailing: `void f() NO_COVERAGE`) leaves a function out of instrumentation; use it only for code that just prints (`print_usage`, `print_error`, `JsonFormatter::format`). `main.cpp` and `terminal.hpp` (needs a real tty) are excluded by file in the Makefile (`COV_IGNORE`).
- Coverage is at 100% and should stay that way, You should always think out issues in a TDD mindset so they can be tested and covered.
- Before creating a funciton write tests for how it should preform and then implement the function.

## Committing
- Use `make format` before staging

## Coding guidelines
- Always use the formatter do not try too hard to get the formatting correct.
- remove braces {} for one line if statements, as long as there are no else's with multi line scopes.
- prefer auto when the type is complex, avoid it when being explicit about types.
- prefer variables with a const qualifier.

## Future Enhancements
- Add more CLI options
- Support for more sorting options
- Sub-second timestamps (would make `*_unix_ms` real milliseconds)
- Recursive directory listing
- File type filtering
