import json
from pathlib import Path
import subprocess
import tempfile
import unittest

from test_cli import BIN, FIX, check, report


# Each case gives a complete translation unit and the expected diagnostic line.
LINUX = {
    "indent": (2, "struct Foo {\n    int value;\n};"),
    "trailing-space": (1, "int value; \t"),
    "line-length": (1, "int " + "a" * 80 + ";"),
    "function-brace": (1, "int f(void) { return 1; }"),
    "control-brace": (4, "void f(int x)\n{\n\tif (x > 0)\n\t{\n\t}\n}"),
    "else-placement": (5, "void f(int x)\n{\n\tif (x > 0) {\n\t}\n\telse {\n\t}\n}"),
    "control-space": (3, "void f(int x)\n{\n\tif(x > 0) {\n\t}\n}"),
    "paren-space": (3, "void f(int x)\n{\n\tif ( x > 0 ) {\n\t}\n}"),
    "sizeof-space": (1, "int n = sizeof (int);"),
    "pointer": (1, "int* p;"),
    "operator-space": (3, "int f(int n)\n{\n\treturn n+1;\n}"),
    "multiple-statements": (3, "void f(void)\n{\n\tint a = 1; ++a;\n}"),
    "multiple-declarations": (1, "int a, b;"),
    "extern-function": (1, "extern int f(int n);"),
    "enum-name": (1, "enum color { red, BLUE };"),
    "macro-name": (1, "#define max_size 128U"),
    "macro-control": (1, "#define LEAVE() return"),
    "macro-statements": (1, "#define BOTH(x) x++; x++"),
    "macro-expression": (1, "#define LIMIT 8 + 4"),
    "bool-literal": (1, "_Bool ready = 1;"),
    "string-copy": (4, '#include <string.h>\nvoid f(char *p)\n{\n\t(void)strcpy(p, "x");\n}'),
    "simple-strto": (4, "long simple_strtol(const char *s, char **end, unsigned int base);\n"
                         "long f(char *p)\n{\n\treturn simple_strtol(p, 0, 10);\n}"),
    "bug": (4, "#define BUG_ON(x) ((void)(x))\nvoid f(int x)\n{\n\tBUG_ON(x);\n}"),
    "alloc-arithmetic": (4, "void *kmalloc(unsigned long n, int flags);\nvoid *f(int n)\n{\n"
                            "\treturn kmalloc(n * sizeof(int), 0);\n}"),
    "zero-tail": (3, "struct packet {\n\tint len;\n\tchar buf[0];\n};"),
}

MYSQL = {
    "tabs": (2, "int Value() {\n\treturn 1;\n}"),
    "indent": (2, "int Value() {\n    return 1;\n}"),
    "trailing-space": (1, "int value;  "),
    "line-length": (1, "int " + "a" * 80 + ";"),
    "function-brace": (2, "int Value()\n{\n  return 1;\n}"),
    "control-brace": (3, "void F(int x) {\n  if (x > 0)\n  {\n  }\n}"),
    "else-placement": (4, "void F(int x) {\n  if (x > 0) {\n  }\n  else {\n  }\n}"),
    "control-space": (2, "void F(int x) {\n  if(x > 0) {}\n}"),
    "paren-space": (2, "void F(int x) {\n  if ( x > 0 ) {}\n}"),
    "sizeof-space": (1, "int n = sizeof (int);"),
    "pointer": (1, "int* p;"),
    "operator-space": (2, "int Add(int x) {\n  return x+1;\n}"),
    "multi-pointer": (1, "int *a, *b;"),
    "member-name": (1, "class Box { int size_; };"),
    "static-member-name": (1, "class Box { static int size; };"),
    "type-name": (1, "struct bad_name {};"),
    "variable-name": (1, "int mixedCase;"),
    "using-namespace": (2, "namespace config {}\nusing namespace config;"),
    "inline-namespace": (1, "inline namespace api {}"),
    "inheritance": (2, "struct Base {};\nclass Child : Base {};"),
    "override": (2, "struct Base { virtual void Run(); };\nstruct Child : Base { void Run(); };"),
    "explicit-ctor": (1, "struct Key { Key(int value); };"),
    "explicit-conversion": (1, "struct Key { operator bool() const; };"),
    "exceptions": (1, "void Fail() { throw 1; }"),
    "include-path": (1, '#include "./value.h"'),
}


class Extended(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="extended lint ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        (self.root / "value.h").write_text("#ifndef VALUE_H_\n#define VALUE_H_\n#endif\n")

    def test_all_supplemental_rules(self):
        base = {s.split()[0] for s in check("--list-rules", "--no-extended", code=0).splitlines()}
        extra = {s.split()[0] for s in check("--list-rules", code=0).splitlines()}
        self.assertEqual(len(base), 105)
        self.assertEqual(len(extra), 155)
        self.assertTrue(base < extra)
        tested = set()
        for prefix, suffix, cases in (("linux-", ".c", LINUX), ("mysql-", ".cpp", MYSQL)):
            files = []
            for name, (_, code) in cases.items():
                f = self.root / (name + suffix)
                f.write_text(code + "\n")
                files.append(f)
            rows = report(*files)["diagnostics"]
            hits = {(Path(d["file"]).stem, d["line"], d["rule"]) for d in rows if d["rule"] not in base}
            for name, (line, _) in cases.items():
                tested.add(prefix + name)
                self.assertIn((name, line, prefix + name), hits, name)
            self.assertTrue(all(rule.startswith(prefix) for _, _, rule in hits))
        self.assertEqual(tested, extra - base)

    def test_clean_linux(self):
        f = self.root / "good.c"
        f.write_text('#include <stdbool.h>\n#define VALUE (1 + 2)\n'
                     '#define UPDATE(x) do { (x)++; (x)++; } while (0)\n'
                     '#if 0\n    extern int foo(int n);  \n#endif\n'
                     'enum color { RED, GREEN };\n'
                     'int count(bool enabled, const int *p)\n{\n'
                     '\tint n = 0;\n\tif (enabled) {\n\t\tn = *p + VALUE;\n'
                     '\t} else {\n\t\tn = sizeof(int);\n\t}\n\treturn n;\n}\n')
        report(f, code=0)

    def test_clean_mysql(self):
        f = self.root / "good.cpp"
        f.write_text('#include <initializer_list>\n'
                     'struct Base { virtual void Run(); };\n'
                     'struct Child : public Base {\n'
                     '  int m_value;\n  static int s_count;\n'
                     '  explicit Child(int value);\n  Child(const Child &other);\n'
                     '  Child(std::initializer_list<int> values);\n'
                     '  explicit operator bool() const;\n  void Run() override;\n};\n'
                     'int Child::s_count = 0;\n'
                     'const char *message = R"(if( a )\n\tusing namespace bad;  \n)";\n'
                     '/*\n\tif(x) {}\n*/\n'
                     'int Add(int value) {\n  return value + 1;\n}\n')
        report(f, code=0)

    def test_union_and_parallel_determinism(self):
        before = report("--no-extended", FIX)["diagnostics"]
        after = report("-j1", FIX)["diagnostics"]
        self.assertEqual([d for d in after if d["rule"].startswith(("c-", "cpp-"))], before)
        self.assertGreater(len(after), len(before))
        self.assertEqual(after, report("-j4", "--extended", FIX)["diagnostics"])

    def test_filter_language_and_cache_separation(self):
        h = self.root / "shared.h"
        h.write_text("struct Bad { int wrong; };\n")
        args = ("--cache", self.root / "cache", "--language", "cpp", h)
        report("--no-extended", *args, code=0)
        data = report(*args)
        self.assertEqual(data["stats"]["hits"], 0)
        self.assertEqual([d["rule"] for d in data["diagnostics"]], ["mysql-member-name"])
        self.assertEqual(report("--no-extended", *args, code=0)["stats"]["hits"], 1)
        filtered = report("--rules", "mysql-member-name", *args)
        self.assertEqual(filtered["stats"]["hits"], 1)
        check("--rules", "mysql-member-name", "--no-extended", h, code=2)
        report("--language", "c", h, code=0)

    def test_database_header_and_system_exclusion(self):
        user = self.root / "app.h"
        user.write_text("struct Row { int field; };\n")
        system = self.root / "system"
        system.mkdir()
        (system / "ext.h").write_text("struct Ext { int wrong; };  \n")
        f = self.root / "unit.c"
        f.write_text('#include "app.h"\n#include <ext.h>\n')
        (self.root / "compile_commands.json").write_text(json.dumps([
            dict(directory=str(self.root), file=f.name,
                 arguments=["cc", "-x", "c++", "-isystem", "system", f.name])
        ]))
        rows = report("-p", self.root)["diagnostics"]
        self.assertEqual([(Path(d["file"]), d["rule"]) for d in rows], [(user, "mysql-member-name")])

    def test_clean_fixtures_both_languages(self):
        report(FIX / "clean.c", FIX / "clean.cpp", code=0)

    def test_skipped_code_and_crlf(self):
        f = self.root / "skip.cpp"
        f.write_bytes(b"#if 0\r\n\tusing namespace nope;  \r\n#else\r\n"
                      b"int value = 1; \r\n#endif\r\n"
                      b"int x = sizeof(/*pad*/ int /*pad*/);\r\n")
        rows = report(f)["diagnostics"]
        self.assertEqual([(d["line"], d["rule"]) for d in rows], [(4, "mysql-trailing-space")])

    def test_kernel_block_depth_and_macro_wrapper(self):
        f = self.root / "depth.c"
        f.write_text("#define BAD(n) do { (n)++; (n)++; } while (1)\n"
                     "void f(void)\n{\nint x = 0;\n\t++x;\n}\n")
        rows = report("--rules", "linux-indent,linux-macro-statements", f)["diagnostics"]
        self.assertEqual([(d["line"], d["rule"]) for d in rows],
                         [(1, "linux-macro-statements"), (4, "linux-indent")])

    def test_width_and_assignment(self):
        for suffix, prefix in (("c", "linux"), ("cpp", "mysql")):
            with self.subTest(suffix=suffix):
                f = self.root / ("width." + suffix)
                f.write_text("int " + "a" * 75 + ";\nint " + "b" * 76 + ";\nint result=0;\n")
                rows = report(f)["diagnostics"]
                self.assertEqual([(d["line"], d["rule"]) for d in rows],
                                 [(2, prefix + "-line-length"), (3, prefix + "-operator-space")])

    def test_mysql_types_and_switch(self):
        f = self.root / "cases.cpp"
        f.write_text("using bad_alias = int;\n"
                     "int Read(int x) {\n  switch (x) {\n    case 1:\n      ++x;\n      break;\n"
                     "    default:\n      break;\n  }\n  return x;\n}\n")
        rows = report("--rules", "mysql-indent,mysql-type-name", f)["diagnostics"]
        self.assertEqual([(d["line"], d["rule"]) for d in rows], [(1, "mysql-type-name")])

    def test_profile_selection(self):
        f = self.root / "probe.c"
        f.write_text("extern void work(void);\n")
        expected = report(f)["diagnostics"]
        self.assertEqual([row["rule"] for row in expected], ["linux-extern-function"])
        self.assertEqual(report("--extended", f)["diagnostics"], expected)
        self.assertEqual(report("--no-extended", f, code=0)["diagnostics"], [])
        for flags in (("--extended", "--no-extended"), ("--no-extended", "--extended")):
            self.assertIn("--no-extended", report(*flags, f, code=2)["errors"][0])
        for prefix in ("linux-", "mysql-"):
            rule = prefix + "indent"
            for flags in (("--rules", rule, "--no-extended"), ("--no-extended", "--rules", rule)):
                self.assertIn(rule, report(*flags, f, code=2)["errors"][0])

    def test_persistent_and_rename(self):
        self.assertIn("extra-harden-lint", check("--version", code=0))
        self.assertIn("--no-extended", check("--help", code=0))
        f = self.root / "a.c"
        f.write_text("extern void work(void);\n")
        p = subprocess.run([BIN, "--persistent", f], input="\n\n", text=True,
                           capture_output=True, timeout=15)
        self.assertEqual(p.returncode, 1)
        self.assertEqual(len(p.stdout.splitlines()), 2)
        for row in p.stdout.splitlines():
            self.assertEqual(json.loads(row)["diagnostics"][0]["rule"], "linux-extern-function")
        q = subprocess.run([BIN, "--persistent", "--no-extended", f], input="\n", text=True,
                           capture_output=True, timeout=15)
        self.assertEqual(q.returncode, 0)
        self.assertEqual(json.loads(q.stdout)["diagnostics"], [])


if __name__ == "__main__":
    unittest.main()
