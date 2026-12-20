---
name: extra-hardened-lint
description: Run extra-harden-lint on C and C++ code, choose the right compiler configuration and rule profile, separate parse errors from findings, and verify fixes or compare a baseline. Use for MISRA, Linux kernel style, or MySQL style lint requests.
---

# Run extra-harden-lint

Establish the requested scope, revision, and target configurations. Use the project's existing build directory and trusted toolchain. Locate `extra-harden-lint` in the checkout or on `PATH`. The examples assume a local binary in the project root. Run `./extra-harden-lint --version` and `./extra-harden-lint --list-rules` to identify the actual build.

## Select the input

| Available evidence | Action |
|---|---|
| A compilation database | Pass `-p` with the database or its directory. Add paths to select entries. Preserve multiple configurations of the same file. |
| A changed header | Scan consuming translation units in each supported language and configuration. Scan the full database if the consumer list is unknown. |
| Standalone source or header | Pass explicit paths. Use `--language cpp` for a standalone C++ `.h`. Put include paths, target, defines, and language standard after `--`. |
| This linter's own source tree | Use the self-check below. It supplies the Clang headers and build definitions. |

A directory scan discovers source files and checks the user headers they include. It can also find generated sources and intentional violation fixtures. Choose paths that match the requested scope. Database path filters select translation units, so a header alone may have no matching entry.

## Select the policy

Version 0.3.0 enables the implemented MISRA checks plus Linux kernel checks for C and MySQL checks for C++. Keep that default for a full scan. Use `--no-extended` only for an explicitly MISRA-only run. Use `--rules` for focused investigation, then restore the requested profile to verify the result. A project style finding can affect the exit status just like a MISRA finding.

For a project with `build/compile_commands.json`, capture JSON and the process status separately. These commands leave the report in a unique temporary file.

```sh
report=$(mktemp) || exit 2
status=0
./extra-harden-lint -p build --json >"$report" || status=$?
printf 'status=%s report=%s\n' "$status" "$report"
```

For fast iteration, add `--cache .extra-harden-cache` and limit parallelism with `-j4` when compiler memory dominates. The profile is part of the cache key. A filter affects reporting. For a final independent check, omit the cache when metadata reliability is uncertain.

## Check extra-harden-lint itself

From this repository's root, build with `make -j4` and run `make test`. To analyze only the linter implementation with its required include paths and macros, use the following commands.

```sh
report=$(mktemp) || exit 2
make_status=0
make -s lint LINT_FLAGS=--json >"$report" || make_status=$?
printf 'make_status=%s report=%s\n' "$make_status" "$report"
```

GNU Make can map any failing recipe to status 2. Read the linter's JSON `exit_code` to distinguish findings from analysis errors. If the report is missing or invalid, inspect the build and stderr. The deliberate findings in `tests/fixtures/violations.*` belong to regression tests and are outside this target.

## Triage and verify

| Linter exit code | Interpretation and action |
|---|---|
| 2 | The run is incomplete. Inspect `errors`, `stats.failed`, and the selected entries. Resolve missing generated headers, language, sysroot, or flags before treating counts as comparable. |
| 1 | The run completed with findings. Group by rule and location. Check the source, macro expansion, and diagnostic family before recommending a fix. |
| 0 | No findings under the selected filters and configurations. Confirm the expected unit count. |

For a change review, use the same binary, target flags, rule profile, and equivalent inputs on both revisions. Normalize paths to repository roots. Match the rule and enclosing code across moved lines. Review additions and removals separately. When a baseline is unavailable, report the current counts without labeling them new.

For a scan request, leave sources unchanged. For a fix request, preserve behavior and add a regression case when a semantic change is possible. Rerun affected tests and the requested scan. Do not silence a finding by switching profiles.

Return the command or effective options, unit and failure counts, findings by family, representative file locations, report path, and any untested configurations. A clean run covers only the implemented checks and parsed paths.
