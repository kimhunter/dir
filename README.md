# dir

A modern C++23 alternative to `ls`. By default it behaves like `ls -lah`: long format, all files, human-readable sizes, with colors.

## Build

Requires `clang++` with C++23 support.

```bash
make -j5
```

The binary is `./dir`. Run `./dir --help` for the full option list.

## Usage

```bash
./dir                     # ls -lah equivalent
./dir /some/path          # list a specific directory
./dir -S --reverse        # sort by size, reversed
./dir --short             # names only, one per line
./dir --json              # pretty-printed JSON output
```

## Highlights

- `ls -lah` behavior by default (long format, hidden files, human sizes, group column, colors)
- Color coding: directories cyan, executables red, symlinks magenta, known script/code extensions green
- Symlink-aware: never follows links, shows `-> target`
- `--date=c|m|a` to show and sort by created/modified/accessed time; `--long-date` for ISO8601
- `--json` for machine-readable output with absolute paths, raw sizes and UTC timestamps
- No third-party dependencies — pure C++23 (`std::format`, `std::filesystem`, hand-written JSON)

## Tests

```bash
make -j5 test                    # build and run the test suite
make -j5 test FILTER=json        # only tests matching "json"
make -j5 coverage                # coverage report (keep at 100%)
```

## Layout

```
src/       scanner, config, formatters, terminal
test/      small header-only test framework + one file per module
```