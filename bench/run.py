"""End-to-end timings, including process startup, input discovery and output."""
import argparse
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
from time import perf_counter

BINARY = Path(__file__).resolve().parents[1] / "extra-harden-lint"


def generate(root, count, functions, heavy):
    (root / "shared.h").write_text("#define LIMIT 33U\n")
    lines = 0
    for i in range(count):
        cpp = bool(i % 2)
        code = '#include "shared.h"\n'
        if heavy:
            code += "#include <string>\n#include <vector>\n" if cpp else "#include <stdlib.h>\n"
        indent, brace = ("  ", " {") if cpp else ("\t", "\n{")
        for j in range(functions):
            code += f"""unsigned step_{i}_{j}(unsigned x){brace}
{indent}unsigned n = x + {i + j}U;
{indent}if (n > LIMIT) {{
{indent}{indent}n -= LIMIT;
{indent}}}
{indent}return n;
}}
"""
        code += f"int flag_{i} = 017;\n"
        lines += code.count("\n")
        (root / f"unit{i}.{'cpp' if cpp else 'c'}").write_text(code)
    return lines


def compare(root, args):
    """Alternate which profile runs first on identical files, with no result cache."""
    samples = [[], []]
    expected = None
    for i in range(args.runs + 1):
        for profile in (i % 2, 1 - i % 2):
            flags = [] if profile else ["--no-extended"]
            command = [BINARY, "--json", "-j", str(args.jobs), *flags, root]
            start = perf_counter()
            p = subprocess.run(command, capture_output=True)
            ms = (perf_counter() - start) * 1000
            if p.returncode != 1:
                raise RuntimeError((p.stderr + p.stdout)[:1400])
            result = json.loads(p.stdout)
            if expected is None:
                expected = result["diagnostics"]
            if (len(expected) != args.files or result["diagnostics"] != expected or
                    result["stats"]["hits"] or result["stats"]["units"] != args.files):
                raise RuntimeError("unexpected diagnostics or cache hits during profile comparison")
            if i:
                samples[profile].append(ms)
    misra, full = map(median, samples)
    print(f"MISRA only {misra:.2f} ms, default {full:.2f} ms, change {full / misra - 1:+.1%}")
    if args.budget_ms and max(misra, full) > args.budget_ms:
        raise SystemExit("parallel time budget exceeded")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--files", type=int, default=128)
    ap.add_argument("--functions", type=int, default=224)
    ap.add_argument("--runs", type=int, default=5)
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    profiles = ap.add_mutually_exclusive_group()
    profiles.add_argument("--no-extended", action="store_true", help="run only MISRA checks")
    profiles.add_argument("--extended", action="store_true", help=argparse.SUPPRESS)
    profiles.add_argument("--compare", action="store_true", help="alternate MISRA-only and default scans")
    ap.add_argument("--headers", action="store_true")
    ap.add_argument("--baseline", action="store_true")
    ap.add_argument("--budget-ms", type=int, help="optional maximum median time for parallel full scan")
    args = ap.parse_args()
    binary = [BINARY] + (["--no-extended"] if args.no_extended else [])
    if args.files < 2 or min(args.functions, args.jobs, args.runs) < 1:
        ap.error("need at least two files and positive counts")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        lines = generate(root, args.files, args.functions, args.headers)
        print(f"{args.files} units, {lines:,} source lines, {args.jobs} workers, {args.runs} repeats", flush=True)
        if args.compare:
            return compare(root, args)
        expected = None

        def measure(name, jobs, mode="", server=None):
            nonlocal expected
            times = []
            for i in range(args.runs):
                flags = []
                hits = 0
                wanted = expected
                if mode:
                    flags = ["--cache", root / (f".cold{i}" if mode == "cold" else ".cold0")]
                    if mode == "warm":
                        hits = args.files
                    if mode in ("unit0.c", "unit1.cpp"):
                        hits = args.files - 1
                        source = root / mode
                        original = source.read_text()
                        if i % 2 == 0:
                            source.write_text(original.replace(" = 017;", " = 123;"))
                            wanted = [d for d in expected if d["file"] != str(source)]
                        else:
                            source.write_text(original.replace(" = 123;", " = 017;"))
                start = perf_counter()
                if server:
                    server.stdin.write(b"\n")
                    server.stdin.flush()
                    output = server.stdout.readline()
                else:
                    p = subprocess.run([*binary, "--json", "-j", str(jobs), *flags, root], capture_output=True)
                    if p.returncode != 1:
                        raise RuntimeError((p.stderr + p.stdout)[:1400])
                    output = p.stdout
                times.append((perf_counter() - start) * 1000)
                result = json.loads(output)
                if expected is None:
                    wanted = expected = result["diagnostics"]
                if (result["exit_code"] != 1 or len(expected) != args.files or wanted != result["diagnostics"] or
                        result["stats"]["hits"] != hits or result["stats"]["units"] != args.files):
                    raise RuntimeError(f"Bad diagnostics or cache behavior in {name}: {result['stats']}")
            # Restore the original violation before the next scenario.
            if mode in ("unit0.c", "unit1.cpp") and args.runs % 2:
                source.write_text(source.read_text().replace(" = 123;", " = 017;"))
                fix = subprocess.run([*binary, "--cache", root / ".cold0", source], capture_output=True)
                if fix.returncode != 1:
                    raise RuntimeError("failed to restore benchmark input")
            ms = median(times)
            print(f"{name:18s} {ms:8.2f} ms  range {min(times):.2f}–{max(times):.2f}", flush=True)
            return ms

        serial = measure("serial", 1)
        parallel = measure("parallel", args.jobs)
        print(f"full scan {lines * 1000 / parallel:,.0f} lines/s, {serial / parallel:.2f}x vs serial")
        if not args.baseline:
            measure("populate cache", args.jobs, "cold")
            def incremental(prefix, proc=None):
                measure(prefix + "unchanged", args.jobs, "warm", proc)
                measure(prefix + "edit C", args.jobs, "unit0.c", proc)
                measure(prefix + "edit C++", args.jobs, "unit1.cpp", proc)

            incremental("CLI ")
            command = [*binary, "--persistent", "-j", str(args.jobs), "--cache", root/".cold0", root]
            with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
                proc.stdin.write(b"\n")
                proc.stdin.flush()
                first = json.loads(proc.stdout.readline())
                if first["diagnostics"] != expected:
                    raise RuntimeError("persistent result differs from full scan")
                incremental("resident ", proc)
                proc.stdin.close()
                if proc.wait(timeout=10) != 1:
                    raise RuntimeError("unexpected resident exit status")
        if args.budget_ms and parallel > args.budget_ms:
            raise SystemExit("parallel time budget exceeded")


if __name__ == "__main__":
    main()
