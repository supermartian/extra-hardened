"""Keep the English reference aligned with the two public CLI profiles."""
import re
import unittest

from test_cli import ROOT, check


class Documentation(unittest.TestCase):
    def test_reference_matches_cli(self):
        reference = (ROOT / "RULES.md").read_text(encoding="utf-8")
        rows = [line for line in reference.splitlines() if line.startswith("| ")]
        documented = [rule for row in rows
                      for rule in re.findall(r"`((?:c|cpp|linux|mysql)-[a-z0-9.-]+)`", row)]
        ids = [line.split()[0] for line in check("--list-rules", code=0).splitlines()]
        self.assertCountEqual(documented, ids)
        misra = [rule for rule in documented if rule.startswith(("c-", "cpp-"))]
        selected = check("--no-extended", "--list-rules", code=0)
        self.assertCountEqual(misra, [line.split()[0] for line in selected.splitlines()])

    def test_readme_examples(self):
        check("tests/fixtures/clean.c", "tests/fixtures/clean.cpp", code=0)
        finding = check("--rules", "c-15.1", "tests/fixtures/violations.c")
        self.assertEqual(len(finding.splitlines()), 1)
        self.assertIn("[c-15.1]", finding)
