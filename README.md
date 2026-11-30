# canlint

A C++20 command-line linter for DBC (CAN database) files. It validates DBC databases, decodes CAN
logs in streaming mode, and differential-tests itself against `cantools`.

## Status

Skeleton only. The CLI parses its arguments and dispatches to `lint`, `decode` and `bench`; each
subcommand currently prints `not implemented`. The DBC lexer, parser, validator and the codec are
added by later tasks.

## Build

Requires CMake 3.25+, a C++20 compiler, and network access at configure time (GoogleTest is fetched
by `FetchContent` for the test build only).

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

With the Visual Studio generator, pass `--config Debug` to the build and `-C Debug` to ctest.

## Test

```sh
ctest --test-dir build --output-on-failure
```

GoogleTest is a development-only dependency; the `canlint` binary has no third-party runtime
dependencies and never touches the network.

## Usage

```sh
canlint <lint|decode|bench> <dbc-path> [log-path]
```

| Command  | Purpose                                    |
| -------- | ------------------------------------------ |
| `lint`   | report problems in a DBC file              |
| `decode` | decode a CAN log using a DBC file          |
| `bench`  | measure streaming decode throughput        |

An unknown command or a missing argument prints the usage to stderr and exits 2.

## Layout

```
src/main.cpp       argument parsing entry point and subcommand dispatch
src/cli/args.*     CliOptions, parse_args, print_usage
tests/             GoogleTest unit tests
```

## Compiler warnings

Warnings are always on: `-Wall -Wextra -Wpedantic -Wconversion` (GCC/Clang) or `/W4` (MSVC).
Configure with `-DCANLINT_WERROR=ON` to treat them as errors; CI does.
