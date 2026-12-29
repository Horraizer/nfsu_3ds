"""Exercise the 3DS console data contract without requiring game data."""
import contextlib
import hashlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

import editions
import m3_files
import prepare

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build_source


class Editions(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.work = Path(directory.name)

    def test_catalog(self):
        for edition in editions.ID:
            sources = editions.normalized(edition)
            rows = prepare.catalog(False, edition)
            self.assertEqual(rows["romfs/props54.bin"]["source"], "roads")
            self.assertNotIn("romfs/props54.bin", prepare.catalog(False))
            direct = [row for row in rows.values() if "/" in row["source"]]
            self.assertEqual(len(direct), 73)
            for row in direct:
                tag, path = row["source"].split("/", 1)
                self.assertEqual(tag, edition)
                self.assertEqual((row["size"], row["sha256"]), sources[path])
                self.assertEqual(row["rebuilt_sha256"], "-")
            for key, digest in zip(("GLOBALB.BUN", "INGAMEB.BUN"), editions.BANKS[edition]):
                self.assertEqual(sources["Global/" + key][1], digest)
            full = prepare.catalog(True, edition)
            self.assertEqual(set(full) - set(rows), {"romfs/" + p for p in m3_files.M3_FILES})
            self.assertEqual({k: full[k] for k in rows}, rows)
        self.assertEqual(len(build_source.romfs_catalog()), 967)

    def test_no_console_import(self):
        for option in ("--prepared", "--reuse-grids"):
            cmd = ["prepare.py", "--pc", str(self.work), "--work", str(self.work / "work"),
                   "--output", str(self.work / "out"), "--edition", "xb", option, str(self.work)]
            error = io.StringIO()
            with patch.object(sys, "argv", cmd), contextlib.redirect_stderr(error):
                with self.assertRaises(SystemExit):
                    prepare.arguments()
            self.assertIn("PC-only", error.getvalue())
        self.assertEqual(list(self.work.iterdir()), [])

    def test_console_addons(self):
        ug, addon = self.work / "ug", self.work / "addon"
        ug.mkdir()
        addon.mkdir()
        for edition in editions.ID:
            cmd = ["prepare.py", "--pc", str(ug), "--work", str(self.work / "work"),
                   "--output", str(self.work / "out"), "--edition", edition,
                   "--addons", str(addon)]
            with patch.object(sys, "argv", cmd):
                args = prepare.arguments()
            self.assertEqual(args.addons, addon.resolve())
            self.assertEqual(args.edition, edition)
        self.assertEqual(set(self.work.iterdir()), {ug, addon})

    def test_m3_manifests(self):
        for edition in (None, *editions.ID):
            self.assertIsNone(m3_files.manifest_donor({}, edition))
            for donor in ("pc", "ps"):
                rows = prepare.catalog(True, edition, donor)
                entries = {}
                for name in m3_files.M3_FILES:
                    key = "romfs/" + name
                    row = rows[key]
                    entries[key] = dict(size=row["size"], sha256=row["sha256"],
                                        source=row["source"], status=edition or "reference")
                self.assertEqual(m3_files.manifest_donor(entries, edition), donor)
                for key, item in entries.items():
                    with self.assertRaises(ValueError):
                        m3_files.manifest_donor({k: v for k, v in entries.items() if k != key}, edition)
                    for field in ("size", "sha256", "source", "status"):
                        with self.subTest(key=key, field=field), self.assertRaises(ValueError):
                            bad = {**entries, key: {**item, field: None}}
                            m3_files.manifest_donor(bad, edition)
                other_donor = "ps" if donor == "pc" else "pc"
                audio = "romfs/" + m3_files.AUDIO
                n, h = m3_files.expected(other_donor, edition)[m3_files.AUDIO]
                stale = {**entries, audio: {**entries[audio], "size": n, "sha256": h}}
                with self.assertRaises(ValueError):
                    m3_files.manifest_donor(stale, edition)
                other = "gc" if edition != "gc" else "ps"
                key = "romfs/" + m3_files.CAR
                size, sha = m3_files.expected(donor, other)[m3_files.CAR]
                entries[key].update(size=size, sha256=sha)
                with self.assertRaises(ValueError):
                    m3_files.manifest_donor(entries, edition)

    def test_table_bounds(self):
        path = self.work / "uv33.bin"
        path.write_bytes(struct.pack("<I4s", 0, b"UV54"))
        editions.check_table(path)
        # A plausible footer must not legitimize extra bytes or a missing span.
        for data in (struct.pack("<II4s", 0, 0, b"UV54"),
                     struct.pack("<6I4s", 2, 0, 1, 3, 12, 1, b"UV54"),
                     struct.pack("<I4s", 0, b"BK54")):
            path.write_bytes(data)
            with self.assertRaises(ValueError):
                editions.check_table(path)

    def test_world_counts(self):
        path = self.work / "square.bin"

        def groups(n, calls, custom=True):
            # Only the header is parsed by this check.
            path.write_bytes(struct.pack("<8I", 0x324C5351, 3762, 551, n, 1, calls, 1606938, 3350214))
            return editions.world_groups(path, custom=custom)

        self.assertEqual(groups(35301, 3748547), 35301)
        self.assertEqual(groups(38600, 4067492), 38600)
        self.assertEqual(groups(40960, 4194304), 40960)
        self.assertEqual(groups(30000, 3000000, False), 30000)
        for args in ((40961, 1), (1, 4194305), (30001, 1, False), (1, 3000001, False)):
            with self.subTest(args=args), self.assertRaises(ValueError):
                groups(*args)

    def test_uv_world_match(self):
        pages = [(1104, 0, 34, 4623, 35301)]
        size = 34 * 16 + 4623 * 20
        editions.check_uv_index(pages, size, {1104: 35301})
        for worlds in ({1104: 38600}, {1105: 35301}):
            with self.assertRaisesRegex(ValueError, "1104"):
                editions.check_uv_index(pages, size, worlds)

    def test_uv_directory_limits(self):
        # Directory metadata only. A valid payload length cannot excuse an
        # invalid page, duplicate road key or out-of-order offset.
        path = self.work / "uv33.bin"

        def check(rows):
            end = sum(count * 16 + vertices * 20 for _, _, count, vertices, _ in rows)
            with path.open("wb") as f:
                f.seek(end)
                for row in rows:
                    f.write(struct.pack("<5I", *row))
                f.write(struct.pack("<I4s", len(rows), b"UV54"))
            editions.check_table(path)

        first = (1104, 0, 1, 3, 35301)
        next_page = (1105, 76, 1, 3, 40960)
        check([first, next_page])
        for bad in ([(1104, 0, 1, 3, 40961)], [(1104, 0, 2, 3, 35301)],
                    [first, (1104, 76, 1, 3, 35301)], [next_page, first]):
            with self.subTest(rows=bad), self.assertRaises(ValueError):
                check(bad)

    def test_lamp_routes(self):
        from sdtools.roads import lamps

        links, routes = lamps.templates()
        archive = (Path(__file__).resolve().parents[1] / "port/routes30.inc").read_text("ascii")
        first = 0
        for name, start, count in routes:
            self.assertEqual(int(start), first)
            self.assertIn(int(count), range(1, 9))
            first += int(count)
            if name.startswith("ug28:/"):
                self.assertIn('"' + name.removeprefix("ug28:/") + 'cars.bin"', archive)
        self.assertEqual(first, len(links))

    def test_pack_contract(self):
        # This is metadata only. No game output is created or packaged.
        files = {key: dict(source=row["source"], status="gc", size=row["size"],
                           sha256=row["sha256"])
                 for key, row in prepare.catalog(False, "gc").items()}
        props = "romfs/props54.bin"
        files[props].update(size=len(props), sha256=hashlib.sha256(props.encode("ascii")).hexdigest())
        files[prepare.ROUTES] = dict(source="roads", status="index", size=12 * 5180,
                                     sha256=prepare.CANONICAL_ROUTES)
        report = dict(edition="gc", complete=True, errors=[], files=files)

        def check(edition="gc"):
            (self.work / "manifest.json").write_text(json.dumps(report), encoding="ascii")
            return build_source.console_catalog(self.work / "romfs", edition)

        self.assertEqual(len(check()), 965)
        saved = files.pop(props)
        with self.assertRaisesRegex(ValueError, "props54"):
            check()
        files[props] = saved
        files[props]["source"] = "field"
        with self.assertRaisesRegex(ValueError, "props54"):
            check()
        files[props]["source"] = "roads"
        with self.assertRaises(ValueError):
            check("xb")
        report["complete"] = False
        with self.assertRaises(ValueError):
            check()
        report["complete"] = True
        files[prepare.MUSIC]["sha256"] = prepare.catalog(False)[prepare.MUSIC]["sha256"]
        with self.assertRaisesRegex(ValueError, "input identity"):
            check()
        files[prepare.MUSIC]["sha256"] = prepare.catalog(False, "gc")[prepare.MUSIC]["sha256"]
        del files["romfs/field.bin"]
        with self.assertRaisesRegex(ValueError, "field.bin"):
            check()


if __name__ == "__main__":
    unittest.main()
