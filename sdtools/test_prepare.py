"""Run with python -B sdtools/test_prepare.py. No PC or prepared assets needed."""
import argparse
import contextlib
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

import prepare


class Checks(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.output = self.root / "output"
        self.work = self.root / "work"
        self.args = argparse.Namespace(output=self.output, work=self.work, prepared=None)

    def test_input_collision(self):
        pc = self.root / "pc"
        pc.mkdir()
        argv = ["prepare.py", "--pc", str(pc), "--addons", str(pc),
                "--work", str(self.work), "--output", str(pc / "out")]
        err = io.StringIO()
        with patch.object(sys, "argv", argv), contextlib.redirect_stderr(err):
            with self.assertRaises(SystemExit):
                prepare.arguments()
        self.assertIn("overlaps an input", err.getvalue())
        self.assertEqual(list(pc.iterdir()), [])

    def test_catalog_and_missing_output(self):
        records = prepare.catalog()
        self.assertEqual(set(prepare.PHASES) | {"pc", "addons", "pack"},
                         {row["source"].split("/")[0] for row in records.values()})
        errors = []
        self.assertFalse(prepare.check_outputs(self.args, records, errors))
        self.assertIn("missing output romfs/cue32.bin from pack", errors)
        self.assertIn("missing output 3ds/UGCareer31/roads30.bin from roads", errors)

    def grid_args(self, cache, extra=()):
        pc = self.root / "pc"
        pc.mkdir(exist_ok=True)
        argv = ["prepare.py", "--pc", str(pc), "--addons", str(pc),
                "--work", str(self.work), "--output", str(self.output),
                "--reuse-grids", str(cache), *extra]
        with patch.object(sys, "argv", argv):
            return prepare.arguments()

    def test_grid_cache_is_only_for_roads(self):
        cache = self.root / "old grids"
        cache.mkdir()
        args = self.grid_args(cache / ".." / cache.name)
        (args.work / "pack").mkdir(parents=True)
        for name in prepare.PHASES:
            (self.root / name).mkdir()
            (self.root / name / "prepare.py").touch()
        with patch.object(prepare, "HERE", self.root), patch.object(prepare.subprocess, "run") as run:
            run.return_value.returncode = 0
            for name in prepare.PHASES:
                with contextlib.redirect_stdout(io.StringIO()):
                    prepare.phase(args, name)
                command = run.call_args.args[0]
                if name == "roads":
                    self.assertEqual(command[-2:], ["--reuse-grids", cache.resolve()])
                else:
                    self.assertNotIn("--reuse-grids", command)
        self.assertEqual(list(cache.iterdir()), [])

    def test_grid_cache_conflicts(self):
        for dest in (self.output, self.work):
            dest.mkdir()
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                self.grid_args(dest)
            self.assertFalse(list(dest.iterdir()))
        cache = self.root / "worlds"
        cache.mkdir()
        for source, extra in ((self.root, ()), (cache / "missing", ()),
                              (cache, ("--prepared", str(cache)))):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                self.grid_args(source, extra)
        self.assertFalse(list(cache.iterdir()))

    def test_directory(self):
        road = self.output / prepare.ROADS
        index = self.output / prepare.ROUTES
        road.parent.mkdir(parents=True)
        count = 5179
        # One literal byte shared by every synthetic archive member.
        span = struct.pack("<I4H", 0, 0, 0, 0, 0)
        contents = b"x" + span * count
        entries = b"".join(struct.pack("<III", 1, 1 + 12 * i, 1) for i in range(count))
        header = struct.pack("<III", 0x30335255, len(contents), count)
        road.write_bytes(contents)
        index.write_bytes(header + entries)
        prepare.check_routes(self.args)
        # A new compression layout changes both page sizes and table offsets.
        # LZ4 block: one literal, an 18-byte match and five final literals.
        page = b"\x1ex\x01\x00\x50xxxxx"
        compressed = struct.pack("<I4H", 0, len(page) - 1, 23, 0, 23)
        packed = page + compressed * count
        road.write_bytes(packed)
        with self.assertRaisesRegex(ValueError, "header or size"):
            prepare.check_routes(self.args)
        new_rows = b"".join(struct.pack("<III", 24, len(page) + 12 * i, 1) for i in range(count))
        index.write_bytes(struct.pack("<III", 0x30335255, len(packed), count) + new_rows)
        prepare.check_routes(self.args)
        road.write_bytes(contents)
        for bad in (header + entries[:-12], bytes(12) + entries,
                    header + struct.pack("<III", 2, 1, 1) + entries[12:]):
            index.write_bytes(bad)
            with self.assertRaises(ValueError):
                prepare.check_routes(self.args)
        index.write_bytes(header + entries)
        road.write_bytes(contents[:-12] + struct.pack("<I4H", 1, 0, 0, 0, 0))
        with self.assertRaisesRegex(ValueError, "invalid packed page"):
            prepare.check_routes(self.args)


if __name__ == "__main__":
    unittest.main()
