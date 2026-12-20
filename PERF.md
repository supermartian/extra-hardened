# Performance measurements

These measurements cover `extra-harden-lint` 0.3.0 on macOS arm64 with 10 logical CPUs, Homebrew LLVM 23.1.2, and a release build compiled with `-O3 -DNDEBUG`. All times are medians in milliseconds.

## Cost of the default checks

| Workload | Paired runs | MISRA only, 105 checks | Default, 155 checks | Change |
|---|---:|---:|---:|---:|
| 128 files, 215,296 lines | 18 | 85.26 | 88.00 | +3.2% |
| 32 files, 12,112 lines with standard library headers | 10 | 268.54 | 270.65 | +0.8% |

`--compare` runs each profile once to warm up, then alternates which profile goes first in each pair. Each scan starts a new process, uses 10 workers, and runs without the linter's result cache. The benchmark compares the JSON findings from both profiles on identical files. The generated code follows the layout and naming conventions so that both profiles produce the same findings.

```sh
python3 bench/run.py --compare --runs 18
python3 bench/run.py --compare --headers --files 32 --functions 50 --runs 10
```

Each workload contains equal numbers of C and C++ files. All files include a shared project header. The first workload has 224 small functions per file. The second has 50 functions per file and includes `<stdlib.h>` in C and `<string>` and `<vector>` in C++. Line counts exclude headers. Parsing the standard library adds work that the source line count does not capture.

## Full and incremental scans

The following measurements use the default checks in a separate series of seven runs per scenario.

| Scenario | 128 files | 32 files with standard library headers |
|---|---:|---:|
| Full scan, one worker | 309.19 | 1,046.91 |
| Full scan, 10 workers | 88.22 | 267.95 |
| Populate the cache, 10 workers | 93.95 | 282.19 |
| New process, unchanged inputs | 30.72 | 35.10 |
| New process, one C file changed | 33.46 | 37.81 |
| New process, one C++ file changed | 33.52 | 97.32 |
| Persistent process, unchanged inputs | 2.22 | 5.26 |
| Persistent process, one C file changed | 3.64 | 7.41 |
| Persistent process, one C++ file changed | 4.05 | 64.20 |

```sh
python3 bench/run.py --runs 7
python3 bench/run.py --headers --files 32 --functions 50 --runs 7
```

Add `--no-extended` to measure MISRA checks alone. Use `--jobs` to set the worker count. The [benchmark script](bench/run.py) times each scan from process launch or request submission until it receives the output. This includes directory traversal and JSON serialization. Persistent measurements exclude the first request. The operating system file cache stays warm between runs.

Each file starts with one octal literal finding. For incremental scans, the script alternates between octal and decimal literals in one file. It verifies that the finding disappears and returns, that other files keep the same findings, and that the cache hit count matches the expected number of unchanged translation units.

In the 128-file workload, full scans with 10 workers took 86.93–102.21 ms. Persistent scans after one C++ edit took 3.91–5.10 ms. These ranges describe this workload and machine.

[CI](.github/workflows/test.yml) tests each profile with 32 files, 80 functions per file, and three repetitions. The parallel full-scan budget is 3,000 ms. Set `--budget-ms` to enforce a different limit on a dedicated runner.
