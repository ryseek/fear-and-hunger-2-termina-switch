"""Small synthetic fixtures only. No game files, console or network required."""
from hashlib import sha256
from pathlib import Path
import stat
import struct
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

import convert


class Converter(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.target = self.root / "output"
        self.zip = self.root / "example.zip"
        self.files = {"js/main.js": b"sample", "data/System.json": b"{}"}
        self.layout = convert.fingerprint((k, str(len(b)).encode()) for k, b in self.files.items())
        self.contents = convert.fingerprint((k, sha256(b).digest()) for k, b in self.files.items())
        config = patch.multiple(convert, LAYOUT=self.layout, CONTENT=self.contents, COUNT=len(self.files))
        config.start()
        self.addCleanup(config.stop)
        self.loader = self.root / "fake.nro"
        # This is a metadata fixture, never executed.
        b = bytearray(256)
        struct.pack_into("<4sII", b, 16, b"NRO0", 0, len(b))
        text = b"sdmc:/switch/F2H2-nx/www\0sdmc:/switch/F2H2-nx/save\0 | V8 | "
        b[96:96+len(text)] = text
        b.extend(struct.pack("<4sI6Q", b"ASET", 0, 56, 4, 60, 16384, 0, 0))
        b.extend(b"\xff\xd8\xff\xd9")
        b.extend(b"Fear & Hunger 2: Termina".ljust(16384, b"\0"))
        self.loader.write_bytes(b)

    def archive(self, extra=None):
        with zipfile.ZipFile(self.zip, "w") as z:
            for name, data in self.files.items():
                z.writestr("TERMINA/www/" + name, data)
            if extra:
                z.writestr(extra, b"excluded")

    def test_zip_and_directory(self):
        self.archive("TERMINA/www/save/file1.sav")
        convert.convert(self.zip, self.target, self.loader)
        app = self.target / "switch/F2H2-nx"
        self.assertFalse((app / "www/save").exists())
        self.assertEqual((app / "www/js/main.js").read_bytes(), b"sample")
        copy = self.root / "second"
        convert.convert(app / "www", copy, self.loader)
        (app / "www/js/main.js").write_bytes(b"edited")
        with self.assertRaises(ValueError):
            convert.verify(self.target)
        convert.verify(copy)

    def test_existing_output_is_preserved(self):
        self.target.mkdir()
        (self.target / "marker").write_text("keep")
        with self.assertRaises(ValueError):
            convert.convert(self.zip, self.target, self.loader)
        self.assertEqual((self.target / "marker").read_text(), "keep")

    def test_reject_unsafe_or_unexpected_input(self):
        for suffix in ("../escape", "data/../../escape", "JS/MAIN.js", "extra.txt",
                       "bad\\name", "config/example.keys", "device:bad"):
            with self.subTest(suffix=suffix):
                self.archive("TERMINA/www/" + suffix)
                with self.assertRaises(ValueError):
                    convert.convert(self.zip, self.target, self.loader)
                self.assertFalse(self.target.exists())
        self.assertFalse((self.root / "escape").exists())

    def test_reject_zip_symlink(self):
        link = zipfile.ZipInfo("TERMINA/www/link")
        link.create_system = 3
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        self.archive(link)
        with self.assertRaisesRegex(ValueError, "link"):
            convert.convert(self.zip, self.target, self.loader)

    def test_corruption_and_wrong_launcher_leave_no_output(self):
        self.files["js/main.js"] = b"edited"
        self.archive()
        with self.assertRaisesRegex(ValueError, "contents"):
            convert.convert(self.zip, self.target, self.loader)
        self.files["js/main.js"] = b"sample"
        self.archive()
        self.loader.write_bytes(self.loader.read_bytes() + b"unexpected payload")
        with self.assertRaisesRegex(ValueError, "standalone"):
            convert.convert(self.zip, self.target, self.loader)
        self.assertFalse(self.target.exists())


if __name__ == "__main__":
    unittest.main()
