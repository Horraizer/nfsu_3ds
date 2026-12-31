"""Small archive and grid validation tests. No game files are needed."""

import hashlib
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import archive


class RoadDataTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def test_prop_coverage(self):
        import prepare

        world = self.root / "300/CIVIC/world.bin"
        entries = [(1303, world), (1304, self.root / "312/MIATA/world.bin")]
        lists = ["1 701 20 423485682", "1 701 20 423485682"]
        fixed = (1303, 701, 20, 423485682)
        other = (1304, 701, 20, 423485682)
        prepare.check_actor_lists({fixed, other}, entries, lists)
        with self.assertRaisesRegex(ValueError, r"1303.*300.*CIVIC.*701.*20.*423485682"):
            prepare.check_actor_lists({other}, entries, lists)
        with self.assertRaisesRegex(ValueError, r"1304.*312.*MIATA"):
            prepare.check_actor_lists({fixed, (1304, 701, 20, 1)}, entries, lists)
        for bad in (lists[:-1], ["1 701 20", lists[1]]):
            with self.assertRaises(ValueError):
                prepare.check_actor_lists({fixed, other}, entries, bad)

    def test_grid_cache(self):
        # A timed field with a single rival and empty hulls and strings.
        key = "10/CIVIC/field.bin"
        record = bytearray(1158)
        struct.pack_into("<4sIII", record, 0, b"DED2", 168, 0, 1)
        path = self.root / key
        path.parent.mkdir(parents=True)
        names = {key: len(record)}
        entry = key.encode("ascii") + b"\0" + struct.pack("<I", len(record))
        identity = hashlib.sha256(entry + hashlib.sha256(record).digest()).hexdigest()
        with patch.object(archive, "GRID_DIGEST", identity):
            with self.assertRaises(FileNotFoundError):
                archive.validate_cache(names, self.root)
            path.write_bytes(record[:-1])
            with self.assertRaisesRegex(ValueError, "Wrong size"):
                archive.validate_cache(names, self.root)
            # The legacy VehicleSpec may have a nonzero byte just past
            # CarDamageLayout::sectors. Keep the adjacent sector intact.
            spec = 260
            record[spec + 643] = 99
            path.write_bytes(record)
            archive.validate_cache(names, self.root)
            # The complete old grid set remains valid, but a combination
            # of legacy and freshly generated clocks must fail.
            with patch.object(archive, "GRID_DIGEST", "new"), patch.object(
                archive, "LEGACY_GRID_DIGEST", identity
            ):
                archive.validate_cache(names, self.root)
                record[24] = 1
                path.write_bytes(record)
                with self.assertRaisesRegex(ValueError, "Unexpected grid content"):
                    archive.validate_cache(names, self.root)
            record[24] = 0
            record[spec + 642] = 1
            path.write_bytes(record)
            with self.assertRaisesRegex(ValueError, "Unexpected grid content"):
                archive.validate_cache(names, self.root)

    def test_shared_uncompressed_page(self):
        # Read two overlapping spans from the same page. Only stored
        # pages are involved, so a compressor is unnecessary here.
        pack = self.root / "roads30.bin"
        index = self.root / "routes30.bin"
        raw = b"abcd"
        data = raw + archive.SPAN.pack(0, 3, 3, 0, 2) + archive.SPAN.pack(0, 3, 3, 1, 2)
        pack.write_bytes(data)
        table = archive.ROW.pack(archive.TAG, len(data), 1) + archive.ROW.pack(6, len(raw), 2)
        index.write_bytes(table)
        hashes = {"1/test.bin": hashlib.sha256(b"abcbcd").digest()}
        archive.check(pack, index, hashes, None)

        pack.write_bytes(b"x" + data[1:])
        with self.assertRaisesRegex(ValueError, "Readback mismatch"):
            archive.check(pack, index, hashes, None)

        pack.write_bytes(data[:-2] + b"\x03\x00")
        with self.assertRaises(AssertionError):
            archive.check(pack, index, hashes, None)

        pack.write_bytes(data)
        index.write_bytes(table[:-1])
        with self.assertRaises(AssertionError):
            archive.check(pack, index, hashes, None)

    def test_catalog_rejects_bad_paths_and_order(self):
        text = self.root / "routes30.inc"
        a = '{"10/lights.bin",32u,40u,1u},\n'
        b = '{"2/hud.dat",20u,52u,1u},\n'
        text.write_bytes((a + b).encode("ascii"))
        self.assertEqual(archive.catalog(text), {"10/lights.bin": 32, "2/hud.dat": 20})
        for invalid in (a + a, b + a, a.replace("10/", "../"), ""):
            with self.subTest(invalid=invalid):
                text.write_bytes(invalid.encode("ascii"))
                with self.assertRaises(ValueError):
                    archive.catalog(text)


if __name__ == "__main__":
    unittest.main()
