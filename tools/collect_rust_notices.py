"""Collect licenses from the exact Rust toolchain used for the build."""

import hashlib
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request


def collect(doc_root, output):
    """Support both historical and current official toolchain layouts."""
    doc_root = Path(doc_root)
    output = Path(output)
    if not doc_root.is_dir():
        return False
    report = None
    for name in ("COPYRIGHT-library.html", "COPYRIGHT.html"):
        matches = sorted(doc_root.rglob(name))
        if matches:
            report = matches[0]
            break
    if report is None:
        return False

    directory = report.parent
    licenses = next(
        (p for p in directory.iterdir() if p.is_dir() and p.name.lower() == "licenses"),
        None,
    )

    # New distributions may ship SPDX license texts in licenses/ instead
    # of the old LICENSE-MIT and LICENSE-APACHE files.
    selected = {}
    for legacy, modern in (("LICENSE-MIT", "MIT.txt"), ("LICENSE-APACHE", "Apache-2.0.txt")):
        candidates = [directory / legacy]
        if licenses:
            candidates.append(licenses / modern)
        source = next((p for p in candidates if p.is_file()), None)
        if source is None:
            return False
        selected[legacy] = source

    output.mkdir(parents=True, exist_ok=True)
    for name, source in selected.items():
        shutil.copyfile(source, output / name)
    shutil.copyfile(report, output / report.name)
    summary = directory / "COPYRIGHT"
    if summary.is_file():
        shutil.copyfile(summary, output / summary.name)
    if licenses:
        shutil.copytree(licenses, output / "licenses", dirs_exist_ok=True)
    return True


def extract_notices(archive, output):
    """Read only regular notice files, never extract executables or paths."""
    with tarfile.open(archive, "r:*") as source:
        for member in source:
            parts = PurePosixPath(member.name).parts
            if not member.isfile() or ".." in parts or parts[0] == "/":
                continue
            # The distribution contains component-specific share/doc trees.
            for i in range(len(parts) - 3):
                if parts[i:i + 2] != ("share", "doc") or parts[i + 2] not in ("rust", "rustc"):
                    continue
                relative = parts[i + 3:]
                if not relative:
                    continue
                if len(relative) == 1 and relative[0] in {
                    "LICENSE-MIT", "LICENSE-APACHE", "COPYRIGHT",
                    "COPYRIGHT-library.html", "COPYRIGHT.html",
                }:
                    pass
                elif relative[0].lower() == "licenses":
                    pass
                else:
                    continue
                target = Path(output, parts[i + 2], *relative)
                target.parent.mkdir(parents=True, exist_ok=True)
                with source.extractfile(member) as reader, target.open("wb") as writer:
                    shutil.copyfileobj(reader, writer)
                break


def collect_from_distribution(release, host, output):
    """Fallback to the official versioned archive if rustup omitted notices."""
    if not re.fullmatch(r"\d+\.\d+\.\d+", release) or not re.fullmatch(r"[a-z0-9_-]+", host):
        raise ValueError(f"Unexpected Rust distribution identity: {release} {host}")
    name = f"rust-{release}-{host}.tar.xz"
    url = f"https://static.rust-lang.org/dist/{name}"
    print(f"Installed license layout incomplete; retrieving notices from {url}", flush=True)
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        archive = temp / name
        with urllib.request.urlopen(url + ".sha256", timeout=60) as response:
            expected = response.read().decode("ascii").split()[0].lower()
        if not re.fullmatch(r"[0-9a-f]{64}", expected):
            raise ValueError("Invalid Rust distribution checksum")
        with urllib.request.urlopen(url, timeout=120) as response, archive.open("wb") as writer:
            shutil.copyfileobj(response, writer)
        with archive.open("rb") as reader:
            actual = hashlib.file_digest(reader, "sha256").hexdigest()
        if actual != expected:
            raise ValueError("Rust distribution checksum mismatch")
        extract_notices(archive, temp / "notices")
        if not collect(temp / "notices", output):
            raise RuntimeError("Rust standard library copyright report or license texts not found in official distribution")


def main():
    sysroot = Path(subprocess.check_output(["rustc", "--print", "sysroot"], text=True).strip())
    identity = subprocess.check_output(["rustc", "--version", "--verbose"], text=True)
    fields = dict(line.split(": ", 1) for line in identity.splitlines() if ": " in line)
    output = Path("release-notices/rust")
    if not collect(sysroot / "share/doc", output):
        collect_from_distribution(fields["release"], fields["host"], output)
    (output / "toolchain.txt").write_text(identity, encoding="utf-8")
    print("Included Rust runtime notices:", ", ".join(sorted(p.name for p in output.iterdir())))


if __name__ == "__main__":
    main()
