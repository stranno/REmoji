import hashlib
from pathlib import Path
import tarfile
import tempfile
import unittest
import zipfile

from collect_rust_notices import collect, extract_notices
from prepare_release import prepare, REQUIRED


class ReleaseTools(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def test_modern_rust_license_layout(self):
        doc = self.root / "share/doc/rust"
        licenses = doc / "licenses"
        licenses.mkdir(parents=True)
        (doc / "COPYRIGHT-library.html").write_text("Rust library copyright")
        (licenses / "MIT.txt").write_text("MIT fixture")
        (licenses / "Apache-2.0.txt").write_text("Apache fixture")
        (licenses / "Unicode-3.0.txt").write_text("Unicode fixture")
        dest = self.root / "out"
        self.assertTrue(collect(self.root / "share/doc", dest))
        self.assertEqual((dest / "LICENSE-MIT").read_text(), "MIT fixture")
        self.assertEqual((dest / "LICENSE-APACHE").read_text(), "Apache fixture")
        self.assertTrue((dest / "licenses/Unicode-3.0.txt").is_file())

    def test_legacy_rust_license_layout(self):
        doc = self.root / "share/doc/rustc"
        doc.mkdir(parents=True)
        (doc / "COPYRIGHT.html").write_text("Rust copyright")
        (doc / "LICENSE-MIT").write_text("MIT fixture")
        (doc / "LICENSE-APACHE").write_text("Apache fixture")
        dest = self.root / "out"
        self.assertTrue(collect(self.root / "share/doc", dest))
        self.assertTrue((dest / "COPYRIGHT.html").is_file())

    def test_missing_notices(self):
        self.assertFalse(collect(self.root / "not-installed", self.root / "out"))

    def test_extract_only_official_archive_notices(self):
        doc = self.root / "package/rustc/share/doc/rust"
        licenses = doc / "licenses"
        licenses.mkdir(parents=True)
        (doc / "COPYRIGHT-library.html").write_text("report")
        (licenses / "MIT.txt").write_text("MIT")
        (licenses / "Apache-2.0.txt").write_text("Apache")
        fake_exe = self.root / "package/rustc/bin/rustc.exe"
        fake_exe.parent.mkdir(parents=True)
        fake_exe.write_bytes(b"fixture")
        archive = self.root / "distribution.tar.xz"
        with tarfile.open(archive, "w:xz") as target:
            target.add(self.root / "package", arcname="rust-example")
        extract_notices(archive, self.root / "notices")
        self.assertTrue(collect(self.root / "notices", self.root / "out"))
        self.assertFalse(list((self.root / "notices").rglob("*.exe")))

    def package(self, missing=None):
        (self.root / "Cargo.toml").write_text('[package]\nversion = "1.0.0"\n')
        (self.root / "CHANGELOG.md").write_text("# Changelog\n\n## 1.0.0\n\nStable.\n\n## 0.1.7\n\nOld.\n")
        archive = self.root / "REmoji-v1.0.0-windows-x64.zip"
        with zipfile.ZipFile(archive, "w") as target:
            for name in (REQUIRED | {"release-notices/rust/COPYRIGHT-library.html"}) - {missing}:
                target.writestr(name, "fixture")
        checksum = archive.with_suffix(".zip.sha256")
        checksum.write_text(hashlib.sha256(archive.read_bytes()).hexdigest() + "  " + archive.name + "\n")
        return archive

    def test_prepare_release(self):
        self.package()
        notes = self.root / "notes.md"
        prepare("v1.0.0", self.root, notes, self.root)
        self.assertEqual(notes.read_text(), "Stable.\n")
        with self.assertRaises(ValueError):
            prepare("v1.0.1", self.root, notes, self.root)

    def test_missing_notice_prevents_release(self):
        self.package("LICENSE")
        with self.assertRaises(ValueError):
            prepare("v1.0.0", self.root, self.root / "notes.md", self.root)

    def test_bad_checksum_prevents_release(self):
        archive = self.package()
        archive.with_suffix(".zip.sha256").write_text("0" * 64 + "  " + archive.name)
        with self.assertRaises(ValueError):
            prepare("v1.0.0", self.root, self.root / "notes.md", self.root)


if __name__ == "__main__":
    unittest.main()
