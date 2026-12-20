# extra-harden-lint

`extra-harden-lint` checks C and C++ source files on Linux and macOS. It uses Clang to parse each translation unit with the project's compiler flags. It reports the file, line, column, rule ID, and message for each finding. It leaves source files unchanged.

**Version 0.3.0 enables all 155 checks by default.** Use `--no-extended` to keep the MISRA-only behavior of 0.2.0. Existing scripts that pass `--extended` still work.

| Language | Default | With `--no-extended` |
|---|---|---|
| C | 55 MISRA C checks and 25 Linux kernel checks | 55 MISRA C checks |
| C++ | 50 MISRA C++ checks and 25 MySQL checks | 50 MISRA C++ checks |

The [rule reference](RULES.md) describes each implemented check, its source, and its limits. A clean scan means the selected checks found no issues in the configurations you supplied. Full MISRA compliance requires additional analysis, review, and deviation records.

## Build and run

Use GNU Make, a C++17 compiler, and matching versions of Clang, LLVM development headers, and the shared `clang-cpp` library. LLVM 19 and 23 are the recommended versions. Run the build commands from the source root. Tests, benchmarks, and packaging use Python 3.

### Ubuntu 24.04 or Debian 12

```sh
sudo apt-get update
sudo apt-get install -y build-essential python3 clang-19 llvm-19-dev libclang-19-dev libclang-cpp19-dev
make -j4 LLVM_CONFIG=llvm-config-19
```

### macOS

Install the Xcode Command Line Tools and Homebrew, then run the following commands.

```sh
brew install llvm
make -j4 LLVM_CONFIG="$(brew --prefix llvm)/bin/llvm-config"
```

Keep the matching LLVM libraries, Clang resource directory, and platform SDK available at runtime. If you change LLVM versions or SDKs, run `make clean` and rebuild.

### Verify the build

```sh
./extra-harden-lint --version
./extra-harden-lint tests/fixtures/clean.c tests/fixtures/clean.cpp
```

The second command exits with status 0 and prints nothing. To see a finding, run the following command against a test fixture. It reports one use of `goto` and exits with status 1.

```sh
./extra-harden-lint --rules c-15.1 tests/fixtures/violations.c
```

## Scan a project

Use a compilation database to preserve the include paths, macros, target, and language of each file. Pass the path to `compile_commands.json` or its directory with `-p`. For a CMake project, enable `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` when configuring the build.

If your database is in `build/`, the first command scans the entire database. The second limits the scan to entries under `src/` and writes a MISRA-only JSON report.

```sh
./extra-harden-lint -p build --cache .extra-harden-cache --stats
./extra-harden-lint --no-extended -p build src --json > report.json
```

The linter reads both `arguments` and `command` entries. It checks each configuration separately and resolves relative paths in compiler options against the entry's working directory. It skips the compiler executable and output options. It forwards [supported parsing flags](src/main.cpp), ignores other unrecognized database flags, and rejects options such as compiler plugins, response files, and precompiled headers. For cross-compilation, provide the appropriate target, sysroot, include paths, and macros.

Without a database, pass one or more files or directories. Put Clang flags after `--`. Relative paths then use the current working directory. The default language standards are C17 and C++17.

```sh
./extra-harden-lint tests/fixtures/clean.c -- -std=c17 -Iinclude -DFEATURE=1
./extra-harden-lint --language cpp include/api.h -- -Iinclude
```

- Directory scans select `.c`, `.C`, `.cc`, `.cpp`, `.cxx`, `.c++`, and `.CPP` files recursively. Specify a standalone header explicitly.
- An included header inherits the translation unit's language. A shared header can receive both C and C++ diagnostics across different translation units.
- For standalone headers, `.h` selects C. The extensions `.H`, `.hh`, `.hpp`, and `.hxx` select C++. Use `--language c` or `--language cpp` to override language detection.

## Select checks

```sh
./extra-harden-lint --list-rules
./extra-harden-lint --no-extended --list-rules
./extra-harden-lint --rules c-15.6,linux-macro-control,mysql-override tests/fixtures
```

`--list-rules` lists the selected profile. `--rules` accepts comma-separated IDs and filters the reported findings and exit status. It does not suppress parse errors or reduce the work needed to build the syntax tree. The linter rejects unknown IDs, wildcard patterns, and Linux or MySQL IDs combined with `--no-extended`. Passing both `--extended` and `--no-extended` is an error.

## Interpret results

| Exit status | Meaning |
|---|---|
| 0 | The scan completed with no findings for the selected checks. |
| 1 | The scan completed with at least one finding. |
| 2 | An argument, input, parsing, or cache error occurred. Results may be incomplete. |

The linter sorts and deduplicates findings by file, line, column, and rule ID. Lines and columns start at 1. Columns count source bytes. Macro diagnostics generally point to the expansion site.

`--json` writes one JSON object to standard output. Use `exit_code` for the result, `diagnostics` for findings, and `errors` for failures. Each finding contains `file`, `line`, `column`, `rule`, and `message`. The `stats` object contains translation units (`units`), worker count (`jobs`), cache hits (`hits`), failed units (`failed`), and scan time in milliseconds (`ms`). Use `--stats` for a summary on standard error. The internal timer excludes process startup and report serialization.

## Speed up repeated scans

The linter runs Clang in process and distributes translation units across workers. It uses up to one worker per logical CPU, capped by the number of units. Limit concurrency with `-j4` if template-heavy C++ builds use too much memory.

`--cache DIR` enables an on-disk cache. The two profiles use separate entries. Changing only `--rules` reuses the same analysis. Cache keys include the executable, working directory, compiler arguments, and relevant environment variables. Before reusing a result, the linter checks file metadata for source files, headers, and include paths, including unsuccessful lookups. It skips failed scans and units that expand time-dependent macros.

Use a trusted, project-specific cache directory. Entries contain local file paths. Keep the source tree stable during a scan. Omit `--cache` for a fresh scan if filesystem timestamps are unreliable or you replaced the toolchain in place.

For editor integration, start a persistent process with the same options you use for a single scan.

```sh
./extra-harden-lint --persistent --cache .extra-harden-cache -p build
```

Write one newline to standard input and flush it for each scan. The process rereads the inputs, revalidates dependencies, and returns one line of JSON. It ignores the contents of each input line. Read `exit_code` for each request. Closing standard input ends the process with the last request's status.

## Codex skills

Use `$extra-hardened` for an end-to-end C or C++ change. Specify the target, configurations, and whether you want a review or an implementation. The repository exposes the [skills directory](skills) through `.agents/skills` for [Codex discovery](https://developers.openai.com/codex/skills/).

| Skill | Use it to |
|---|---|
| [`$extra-hardened`](skills/extra-hardened/SKILL.md) | Connect the module contract, user-visible behavior, static analysis, and runtime verification. |
| [`$extra-hardened-modules`](skills/extra-hardened-modules/SKILL.md) | Design source boundaries, build options, service dependencies, and teardown using Linux and MySQL patterns. |
| [`$extra-hardened-docs`](skills/extra-hardened-docs/SKILL.md) | Write Linux-style guides and API contracts in the project's documentation format. |
| [`$extra-hardened-lint`](skills/extra-hardened-lint/SKILL.md) | Select translation units and rules, diagnose partial scans, and compare equivalent baselines. |
| [`$extra-hardened-asan`](skills/extra-hardened-asan/SKILL.md) | Build an instrumented test binary, verify execution, and interpret AddressSanitizer reports. |

To reuse the combined skill elsewhere, run `python3 tools/package_skill.py` and extract `extra-hardened.tar.gz` into another project's `.agents/skills/` directory. The archive contains a single `extra-hardened/` folder with all four guides and the license. The destination still needs its own compiler, linter, and tests.

## Test and package

| Command | Result |
|---|---|
| `make test` | Run the CLI, rule coverage, cache, and skill packaging tests. |
| `make lint` | Scan the linter's own sources with its Clang include paths and definitions. Findings make this target fail. |
| `make -j4 asan-test` | Build a separate instrumented linter in `build/asan/` and run the tests against it. |
| `make bench` | Measure full and incremental scans with all checks enabled. |
| `python3 bench/run.py --compare` | Compare MISRA-only and default scans on identical inputs. |
| `make skill-dist` | Create the standalone `extra-hardened.tar.gz` skill. |
| `make dist` | Build the standalone skill and `extra-harden-lint-src.tar.gz` with the source, tests, documentation, five skills, and license. |

For a machine-readable self-check, use `make -s lint LINT_FLAGS=--json` and read the JSON `exit_code`. GNU Make reports a nonzero recipe status as a build failure. The ASan target requires the matching compiler runtime (for example, `libclang-rt-19-dev` on Ubuntu with Clang 19). It instruments the linter. To check a program's memory behavior, build and run that program with ASan.

See [benchmark results and methodology](PERF.md) and the [Linux and macOS CI workflow](.github/workflows/test.yml).

When adding a check, register its ID in [src/rules.cpp](src/rules.cpp), document its trigger in [RULES.md](RULES.md), and add a test with the expected line and ID. The [MISRA tests](tests/test_cli.py) use annotated fixtures. The [Linux and MySQL tests](tests/test_extended.py) use individual translation units.

## License

The [MIT + NO CLAUDE License (MITNC-1.0)](LICENSE) applies to this project. Section 2 defines excluded parties. The SPDX identifier is `LicenseRef-MITNC-1.0`. See the [upstream license](https://github.com/the-shop/mitnc). Dependencies retain their respective licenses.
