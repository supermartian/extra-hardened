---
name: extra-hardened-asan
description: Build and test local C and C++ user-space code with AddressSanitizer on Linux and macOS. Use for instrumented regression tests, interpreting an existing ASan failure, or validating a memory-lifetime fix.
---

# Verify a change with AddressSanitizer

Identify the executable that actually runs the changed code, the test or input that exercises it, and the compiler used to build it. Preserve the normal build. Use a separate output directory for instrumented objects and binaries. For Linux kernel code, use the tree's [KASAN workflow](https://docs.kernel.org/dev-tools/kasan.html) and authorized kernel test environment. The commands below target user-space programs.

## Choose the build path

**This repository.** From the root of extra-harden-lint, run the regression suite against the instrumented executable.

```sh
make -j4 asan-test
```

This builds `build/asan/extra-harden-lint` and directs the Python tests to that path. The test recipe requests sanitizer status 86 to distinguish runtime errors from lint findings. A runtime configured to abort can terminate by signal instead. The compiler and linker instrument the project's own sources. Prebuilt LLVM and Clang libraries retain their original instrumentation.

The C and C++ files passed to the linter are parsed, never executed. To evaluate their runtime behavior, instrument the application or test binary that runs them.

**Another project.** Prefer its sanitizer preset or dedicated target. Check the verbose compile and final link commands, including libraries built in separate subprojects. For a single-configuration CMake build with [CTest 3.20 or later](https://cmake.org/cmake/help/latest/manual/ctest.1.html), adapt this baseline to the project's existing toolchain and flags. Start with a fresh build directory.

```sh
flags="-O1 -g -fno-omit-frame-pointer -fsanitize=address"
cmake -S . -B build/asan -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_C_FLAGS_DEBUG="$flags" -DCMAKE_CXX_FLAGS_DEBUG="$flags" \
  -DCMAKE_EXE_LINKER_FLAGS_DEBUG="-fsanitize=address"
cmake --build build/asan --parallel 4 --verbose
ctest --test-dir build/asan --output-on-failure --no-tests=error
```

For Make or a custom build, pass `-fsanitize=address` when compiling each relevant C and C++ translation unit and when linking the final executable. Use the compiler driver for the final link. Preserve required ABI, sysroot, and feature flags. Match the runtime to the compiler. Watch for stale objects, a different test binary on `PATH`, and plugins loaded by an uninstrumented host.

## Establish what ran

1. Verify the actual executable path and that instrumentation reached the changed code. Inspect the compile and link lines. For a dynamic runtime, `otool -L` on macOS or `readelf -d` on Linux can confirm a runtime dependency. A static runtime need not appear in that list.
2. Run the smallest relevant test first, then the affected suite. For lifetime changes, exercise ordinary completion, cancellation, partial initialization, and teardown with outstanding work as applicable. Record the test count. A successful build or an empty test selection provides no runtime result.
3. Preserve stderr and the original process status. Inspect the first sanitizer report before repeated failures. A failing test assertion, missing runtime, timeout, and memory violation need different fixes.

## Interpret a report

Use a matching `llvm-symbolizer` on `PATH` or set `ASAN_SYMBOLIZER_PATH` to its absolute path. On macOS, run `dsymutil` against the matching debug executable if file and line information is missing. Retain the exact binary and symbols until the failure is understood.

Record the error class, access size, thread, first relevant project frame, and applicable allocation and release stacks. Trace the invalid access back to the owner and its lifetime invariant. If asked to fix it, add a focused regression test, repair the ownership or bounds error, then rerun the original case and the suite with instrumentation still enabled. Keep suppressions separate from fixes.

[Clang's ASan guide](https://clang.llvm.org/docs/AddressSanitizer.html) describes symbolization, runtime linking, and platform support. Leak detection is normally enabled with Clang ASan on Linux. On macOS, request `detect_leaks=1` only with a runtime that supports it. Record whether leak checking ran. Preserve relevant existing runtime options. Keep sanitizer measurements separate from release benchmarks.

Report compiler and platform, instrumented targets, tests exercised, status, the first actionable stack if present, and remaining gaps. Limit a clean result to the executed paths.
