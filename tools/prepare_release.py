"""Validate the exact tagged release bundle and derive notes from CHANGELOG."""

import hashlib
from pathlib import Path
import re
import sys
import tomllib
import zipfile


REQUIRED = {
    "remoji.exe", "LICENSE", "README.md", "DEVELOPMENT.md",
    "CHANGELOG.md", "THIRD_PARTY_NOTICES.md",
    "assets/FONT-LICENSE.txt", "assets/FONT-CC-BY-SA-4.0.txt",
    "assets/FLUENT-LICENSE.txt", "assets/TWEMOJI-LICENSE.txt",
    "data/UNICODE-LICENSE.txt",
    "release-notices/rust/LICENSE-MIT",
    "release-notices/rust/LICENSE-APACHE",
    "release-notices/rust/toolchain.txt",
}
COPYRIGHT_REPORTS = {
    "release-notices/rust/COPYRIGHT-library.html",
    "release-notices/rust/COPYRIGHT.html",
}


def prepare(tag, directory, notes, root=Path(".")):
    root = Path(root)
    directory = Path(directory)
    with (root / "Cargo.toml").open("rb") as source:
        version = tomllib.load(source)["package"]["version"]
    if not re.fullmatch(r"v\d+\.\d+\.\d+", tag) or tag != f"v{version}":
        raise ValueError(f"Expected stable version tag v{version}, got {tag}")

    archive = directory / f"REmoji-{tag}-windows-x64.zip"
    checksum = archive.with_suffix(".zip.sha256")
    fields = checksum.read_text(encoding="ascii").split()
    if len(fields) != 2 or fields[1] != archive.name or not re.fullmatch(r"[0-9a-fA-F]{64}", fields[0]):
        raise ValueError("Invalid release checksum format or archive filename")
    with archive.open("rb") as source:
        actual = hashlib.file_digest(source, "sha256").hexdigest()
    if actual != fields[0].lower():
        raise ValueError("Release ZIP SHA-256 mismatch")

    with zipfile.ZipFile(archive) as source:
        names = set(source.namelist())
        missing = REQUIRED - names
        if missing or not names.intersection(COPYRIGHT_REPORTS):
            raise ValueError(f"Incomplete release package: {sorted(missing)}; Rust report present: {bool(names.intersection(COPYRIGHT_REPORTS))}")
        corrupt = source.testzip()
        if corrupt:
            raise ValueError(f"Corrupt ZIP member: {corrupt}")

    changelog = (root / "CHANGELOG.md").read_text(encoding="utf-8")
    pattern = rf"^## {re.escape(version)}\s*\n(.*?)(?=^## |\Z)"
    matches = re.findall(pattern, changelog, flags=re.MULTILINE | re.DOTALL)
    if len(matches) != 1 or not matches[0].strip():
        raise ValueError(f"Missing/ambiguous changelog entry for {version}")
    Path(notes).write_text(matches[0].strip() + "\n", encoding="utf-8")
    print(f"Verified {archive.name} and SHA-256; release notes generated")


if __name__ == "__main__":
    prepare(*sys.argv[1:])
