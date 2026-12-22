#!/usr/bin/env python3
"""Exercise the release archive's inventory, byte and file type checks."""

import io
from pathlib import Path
import tarfile
import tempfile
import unittest

import check_package


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        base = check_package.ROOT / "build/package"
        base.mkdir(parents=True, exist_ok=True)
        scratch = tempfile.TemporaryDirectory(dir=base)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.archive = self.root / "TMP11x.tar.gz"
        self.output = self.root / "extracted"
        self.files = {"LICENSE": b"notice", "include/TMP11x/TMP11x.h": b"header"}

    def unpack(self, members):
        with tarfile.open(self.archive, "w:gz") as archive:
            for name, value in members:
                item = tarfile.TarInfo(name)
                if value is None:
                    item.type = tarfile.SYMTYPE
                    item.linkname = "../unowned"
                    archive.addfile(item)
                else:
                    item.size = len(value)
                    archive.addfile(item, io.BytesIO(value))
        check_package.extract_checked(self.archive, self.output, self.files)

    def test_exact_members(self):
        self.unpack(self.files.items())
        self.assertEqual({name: (self.output / name).read_bytes() for name in self.files}, self.files)

    def test_missing_notice(self):
        with self.assertRaisesRegex(ValueError, "missing archive members.*LICENSE"):
            self.unpack([("include/TMP11x/TMP11x.h", b"header")])

    def test_changed_bytes_with_same_length(self):
        with self.assertRaisesRegex(ValueError, "bytes differ"):
            self.unpack([("LICENSE", b"NOTICE")])

    def test_duplicate_or_extra_name(self):
        for name in ("LICENSE", "../escape.h", "C:/escape.h", "include\\TMP11x\\TMP11x.h",
                     "docs/reference/source/vendor.pdf", "test/fake.cpp", "examples/common/Tmp11xCli.cpp"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "archive member"):
                self.unpack([*self.files.items(), (name, b"notice")])
        self.assertFalse((self.root / "escape.h").exists())

    def test_link_disguised_as_required_header(self):
        with self.assertRaisesRegex(ValueError, "non-regular"):
            self.unpack([("LICENSE", b"notice"), ("include/TMP11x/TMP11x.h", None)])

    def test_manifest_omits_required_header(self):
        (self.root / "LICENSE").write_bytes(b"notice")
        with self.assertRaisesRegex(ValueError, "export differs"):
            check_package.pack(self.root, self.archive, {"export": {"include": ["LICENSE"]}}, self.files)
        self.assertFalse(self.archive.exists())

    def test_external_target_boundaries(self):
        app = self.root / "test/consumer"
        headers = self.root / "moved prefix/include"
        shared = self.root / "examples/shared_bus"
        includes = [{"path": str(headers)}]
        unit = {"path": "public_routes.cpp", "compileGroupIndex": 0}
        target = {"compileGroups": [{"includes": includes}], "sources": [unit]}

        def check(name):
            check_package.check_target(name, target, app, headers, None, check_package.QUALIFICATION)

        check("public_routes")
        includes.append({"path": str(shared)})
        with self.assertRaisesRegex(ValueError, "include directories"):
            check("public_routes")
        unit["path"] = "shared_owner.cpp"
        check("shared_owner")
        unit["path"] = str(check_package.ROOT / "test/consumer/shared_owner.cpp")
        with self.assertRaisesRegex(ValueError, "compiled outside"):
            check("shared_owner")
        includes.append({"path": str(check_package.ROOT / "src")})
        with self.assertRaisesRegex(ValueError, "include directories"):
            check("shared_owner")

    def test_installed_peer_archive(self):
        lib = self.root / "lib"
        lib.mkdir()
        (lib / "libTMP11x.a").touch()
        (lib / "libTMP1x2.a").touch()
        with self.assertRaisesRegex(ValueError, "unexpected installed files.*libTMP1x2"):
            check_package.check_install(self.root, self.files)

    def test_readme_links_resolve_in_the_archive(self):
        files = {"README.md": b"[license](LICENSE) [board](docs/board.md#pins)", "LICENSE": b"notice"}
        with self.assertRaisesRegex(ValueError, "README.md: link outside.*docs/board.md"):
            check_package.check_packaged_links(files)
        files["README.md"] = b"[license](LICENSE) [online guide](https://example.org/board#pins)"
        check_package.check_packaged_links(files)

    def test_notice_required_in_source(self):
        (self.root / "LICENSE").write_text("MIT License\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "LICENSE missing"):
            check_package.inventory(self.root)


if __name__ == "__main__":
    unittest.main()
