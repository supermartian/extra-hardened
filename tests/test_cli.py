import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / os.environ.get("EXTRA_HARDEN_LINT_BIN", "extra-harden-lint")
FIX = ROOT / "tests" / "fixtures"


def check(*args, code=1):
    p = subprocess.run([BIN, *args], capture_output=True, text=True)
    if p.returncode != code:
        raise AssertionError(f"{args}: exit {p.returncode}, expected {code}\n{p.stderr}\n{p.stdout[:2000]}")
    return p.stdout


def report(*args, code=1):
    return json.loads(check("--json", *args, code=code))


class Rules(unittest.TestCase):
    def test_version(self):
        version = check("--version", code=0)
        for label in ("C:2025", "C++:2023", "TC1:2026"):
            self.assertIn(label,version)

    def test_all_checks_and_locations(self):
        advertised = {row.split()[0] for row in check("--no-extended", "--list-rules", code=0).splitlines()}
        tested = set()
        for lang in ("c", "cpp"):
            f = FIX / ("violations." + lang)
            want = {(n, lang + "-" + rule)
                    for n, line in enumerate(f.read_text().splitlines(), 1)
                    if "// expect " in line for rule in line.split("// expect ")[1].split()}
            tested.update(r for _, r in want)
            rows = report("--no-extended", f)["diagnostics"]
            self.assertTrue(all(d["column"] > 0 and Path(d["file"]) == f for d in rows))
            found = {(d["line"], d["rule"]) for d in rows}
            self.assertEqual(want, found)
        self.assertEqual(tested, advertised)

    def test_clean(self):
        self.assertEqual(report(FIX/"clean.c", FIX/"clean.cpp", code=0)["diagnostics"], [])

    def test_rule_filter(self):
        data = report("--rules", "c-15.1", FIX/"violations.c")
        self.assertEqual([d["rule"] for d in data["diagnostics"]], ["c-15.1"])
        check("--rules", "c-999.1", FIX/"clean.c", code=2)

    def test_parallel_determinism(self):
        self.assertEqual(report("-j", "1", FIX)["diagnostics"], report("-j", "4", FIX)["diagnostics"])


class Project(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="lint project ")
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name).resolve()
        self.f = self.base / "main.c"
        self.f.write_text("int f(void)\n{\n\treturn 0;\n}\n")

    def test_errors(self):
        self.assertTrue(report(self.base/"absent.c", code=2)["errors"])
        self.f.write_text('#include "bad.h"\n')
        data = report(self.base, code=2)
        self.assertTrue(data["errors"])
        self.assertEqual(data["stats"]["failed"], 1)

    def test_database(self):
        db = self.base / "compile_commands.json"
        (self.base/"inc").mkdir()
        (self.base/"inc"/"value.h").write_text("#define VALUE 010\n")
        self.f.write_text('#include "value.h"\n#if ENABLED\nint k = VALUE;\n#endif\n')
        db.write_text(json.dumps([
            dict(directory=str(self.base), file="main.c", command="cc -Iinc -DENABLED=0 -c main.c -o x.o"),
            dict(directory=str(self.base), file="main.c", arguments=["cc","-Iinc","-DENABLED=1","-c","main.c"])
        ]))
        data = report("-p", self.base)
        self.assertEqual(data["stats"]["units"], 2)
        self.assertEqual(data["diagnostics"][0]["rule"], "c-7.1")
        self.assertFalse((self.base/"x.o").exists())

    def test_recursion_cycle(self):
        self.f.write_text("void b(void); void a(void){ b(); } void b(void){ a(); }")
        self.assertEqual(len(report(self.f, "--rules", "c-17.2")["diagnostics"]), 2)

    def test_dependency_cache(self):
        h = self.base/"shared.h"
        h.write_text("static int f(void)\n{\n\treturn 012;\n}\n")
        for f in (self.f, self.base/"second.c"):
            f.write_text('#include "shared.h"\n')
        (self.base/"other.c").write_text("int k = 0;\n")
        args = ("--cache", self.base/".cache", self.base)
        cold = report(*args)
        self.assertEqual(len(cold["diagnostics"]), 1)
        self.assertEqual(cold["stats"]["hits"], 0)
        warm = report(*args)
        self.assertEqual(cold["diagnostics"], warm["diagnostics"])
        self.assertEqual(warm["stats"]["hits"], 3)
        h.write_text("static int f(void)\n{\n\treturn 123;\n}\n")
        self.assertEqual(report(*args, code=0)["stats"]["hits"], 1)
        self.assertEqual(report(*args, "--", "-DTEST=1", code=0)["stats"]["hits"], 0)

    def test_cache_integrity_and_filter(self):
        self.f.write_text("int n = 012;")
        args = ("--cache", self.base/".cache", self.f)
        report(*args, "--rules", "c-15.1", code=0)
        self.assertEqual(report(*args)["stats"]["hits"], 1)
        entry, = (self.base/".cache").iterdir()
        entry.write_bytes(b"truncated")
        self.assertEqual(report(*args)["stats"]["hits"], 0)
        self.f.write_text("int n = 123;")
        self.assertEqual(report(*args, code=0)["stats"]["hits"], 0)

    def test_recovery_and_shadowing(self):
        early = self.base / "first"
        late = self.base / "last"
        early.mkdir()
        late.mkdir()
        self.f.write_text('#include <cfg.h>\nint n = VALUE;\n')
        args = ("--cache", self.base/".cache", self.f, "--", "-I", early, "-I", late)
        report(*args, code=2)
        (late/"cfg.h").write_text("#define VALUE 1\n")
        self.assertFalse(report(*args, code=0)["stats"]["hits"])
        (early/"cfg.h").write_text("#define VALUE 010\n")
        self.assertEqual(report(*args)["diagnostics"][0]["rule"], "c-7.1")

    def test_reject_plugin_and_no_outputs(self):
        check(self.f, "--", "-fplugin=bad.so", code=2)
        check(self.f, "--", "-o", self.base/"wrong.o", code=2)
        self.assertFalse((self.base/"wrong.o").exists())

    def test_shadowed_names_and_discard(self):
        f = self.base/"shadow.cpp"
        f.write_text("namespace app { int printf(int n) { return n; } }\n"
                     "int caller() { (void)app::printf(2); return app::printf(3); }")
        report(f, code=0)

    def test_database_directory_with_relative_flags(self):
        (self.base/"includes").mkdir()
        (self.base/"includes"/"config.h").write_text("#define BAD 012\n")
        self.f.write_text('#include "config.h"\nint number = BAD;\n')
        (self.base/"compile_commands.json").write_text(json.dumps([
            dict(directory=str(self.base), file="main.c", arguments=["cc","-Iincludes","main.c"]),
            dict(directory=str(self.base), file="gone.c", arguments=["cc","-c","gone.c"])
        ]))
        data=report("-p",self.base,self.f)
        self.assertEqual(data["stats"]["units"],1)
        self.assertEqual(data["diagnostics"][0]["rule"],"c-7.1")

    def test_header_dialects(self):
        h=self.base/"both.h"
        h.write_text("int f(void) { return 010; }")
        self.assertEqual({d["rule"] for d in report(h)["diagnostics"]}, {"c-7.1", "linux-function-brace"})
        self.assertEqual(report("--language","cpp",h)["diagnostics"][0]["rule"], "cpp-5.13.3")

    def test_volatile_macro_not_cached(self):
        self.f.write_text("const char *stamp = __TIME__;")
        args=("--cache",self.base/".cache",self.f)
        report(*args,code=0)
        self.assertEqual(report(*args, code=0)["stats"]["hits"],0)

    def test_smart_pointers(self):
        f=self.base/"owned.cpp"
        f.write_text("#include <memory>\n"
                     "void f() { auto p = std::make_unique<int>(42); (void)p.release(); }")
        data=report(f, "--rules", "cpp-21.6.1,cpp-21.6.2")
        self.assertEqual([d["rule"] for d in data["diagnostics"]], ["cpp-21.6.1","cpp-21.6.2"])

    def test_persistent_revalidates_every_scan(self):
        with subprocess.Popen([BIN, "--persistent", "-j1", "--cache", self.base/".cache", self.f],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as p:
            def scan():
                p.stdin.write("\n")
                p.stdin.flush()
                return json.loads(p.stdout.readline())

            self.assertEqual(scan()["exit_code"], 0)
            self.assertEqual(scan()["stats"]["hits"], 1)
            self.f.write_text("int number = 012;")
            self.assertEqual(scan()["exit_code"], 1)
            self.f.write_text("int number = ;")
            self.assertEqual(scan()["exit_code"], 2)
            self.f.write_text("int number = 123;")
            self.assertEqual(scan()["exit_code"], 0)
            p.stdin.close()
            self.assertEqual(p.wait(timeout=5), 0)

    def test_missing_header_becomes_available(self):
        self.f.write_text('#if __has_include("extra.h")\n#include "extra.h"\n#endif\n')
        args = ("--cache", self.base/".cache", self.f)
        report(*args, code=0)
        (self.base/"extra.h").write_text("int a = 011;\n")
        self.assertEqual(report(*args)["stats"]["hits"], 0)


if __name__ == "__main__":
    unittest.main()
