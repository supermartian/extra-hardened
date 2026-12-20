"""Check that the repository and the portable skill work without each other."""
from pathlib import Path
import posixpath
import re
import tarfile
import tempfile
import unittest

from tools.package_skill import ROOT, NAME, TOPICS, bundle


def links(text):
    return [link for link in re.findall(r"\]\(([^)]+)\)", text) if not link.startswith("https://")]


class SkillDistribution(unittest.TestCase):
    def test_repo_discovery(self):
        skills = ROOT / ".agents" / "skills"
        entries = {NAME, *(f"{NAME}-{topic}" for topic in TOPICS)}
        for name in entries:
            with self.subTest(name=name):
                entry = skills / name / "SKILL.md"
                text = entry.read_text(encoding="utf-8")
                self.assertIn(f"name: {name}", text.split("---", 2)[1].splitlines())
                self.assertTrue((entry.parent / "agents" / "openai.yaml").is_file())
                for link in links(text):
                    self.assertTrue((entry.parent / link).is_file(), link)

    def test_portable_skill_is_self_contained(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "skill.tar.gz"
            bundle(path)
            with tarfile.open(path, "r:gz") as archive:
                files = {}
                for member in archive:
                    self.assertTrue(member.isfile())
                    self.assertTrue(member.name.startswith(NAME + "/"))
                    self.assertEqual(posixpath.normpath(member.name), member.name)
                    files[member.name] = archive.extractfile(member).read()

        self.assertEqual(files[f"{NAME}/LICENSE"], (ROOT / "LICENSE").read_bytes())
        self.assertIn(f"{NAME}/agents/openai.yaml", files)
        main = f"{NAME}/SKILL.md"
        self.assertEqual([name for name in files if name.endswith("/SKILL.md")], [main])
        pending, reached = [main], set()
        while pending:
            page = pending.pop()
            if page in reached:
                continue
            reached.add(page)
            self.assertIn(page, files)
            text = files[page].decode("utf-8")
            if page != main:
                self.assertFalse(text.startswith("---\n"))
            for link in links(text):
                target = posixpath.normpath(posixpath.join(posixpath.dirname(page), link))
                self.assertIn(target, files)
                pending.append(target)
        self.assertEqual(reached, {name for name in files if name.endswith(".md")})
        for topic in TOPICS:
            self.assertIn(f"{NAME}/references/{topic}.md", reached)
