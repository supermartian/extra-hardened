"""Bundle the four repository skills as references of one portable Codex skill."""
from io import BytesIO
from pathlib import Path
import tarfile


ROOT = Path(__file__).resolve().parents[1]
NAME = "extra-hardened"
TOPICS = ("modules", "docs", "lint", "asan")


def bundle(destination):
    skills = ROOT / "skills"
    entry = skills / NAME
    main = (entry / "SKILL.md").read_text(encoding="utf-8")
    files = {"LICENSE": (ROOT / "LICENSE").read_bytes(),
             "agents/openai.yaml": (entry / "agents/openai.yaml").read_bytes()}
    for topic in TOPICS:
        source = skills / f"{NAME}-{topic}"
        link = f"../{source.name}/SKILL.md"
        title = f"references/{topic}.md"
        if f"]({link})" not in main:
            raise ValueError(f"Missing skill link to {source.name}")
        main = main.replace(f"]({link})", f"]({title})")
        # Only the entry point should participate in skill discovery.
        text = (source / "SKILL.md").read_text(encoding="utf-8")
        header, separator, body = text.partition("\n---\n")
        if not separator or not header.startswith("---\n") or f"name: {source.name}" not in header.splitlines():
            raise ValueError(f"Invalid frontmatter in {source.name}")
        for ref in sorted((source / "references").glob("*.md")):
            body = body.replace(f"](references/{ref.name})", f"]({topic}/{ref.name})")
            files[f"references/{topic}/{ref.name}"] = ref.read_bytes()
        files[title] = body.lstrip().encode("utf-8")
    files["SKILL.md"] = main.encode("utf-8")

    with tarfile.open(destination, "w:gz") as archive:
        for path, data in sorted(files.items()):
            info = tarfile.TarInfo(f"{NAME}/{path}")
            info.size = len(data)
            info.mode = 0o644
            archive.addfile(info, BytesIO(data))


if __name__ == "__main__":
    bundle(ROOT / f"{NAME}.tar.gz")
