"""Build the complete 3DS road data after the field and Olympic stages."""

import argparse
import os
import re
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# Linear algebra inside the geometry and vehicle packers should not start
# nested pools. The outer loop already processes several jobs at once.
os.environ["OPENBLAS_NUM_THREADS"] = "1"
os.environ["OMP_NUM_THREADS"] = "3"

import archive
import grids
import worlds
from host import SOURCE, compile_host

ROOT = SOURCE.parents[1]


def slots(path):
    pattern = r"\{(\d+,\d+,\d+,\d+,\d+,\d+,\d+,-?\d+,-?\d+,\d+)\}"
    rows = [tuple(map(int, s.split(","))) for s in re.findall(pattern, path.read_text("ascii"))]
    if len(rows) != 139 or len({r[2] for r in rows}) != len(rows):
        raise ValueError(f"Unexpected event table in {path}")
    return rows


def prepare(pc, addons, output, work, reuse_grids=None):
    for path in (work, output):
        if any(path.is_relative_to(root) for root in (pc, addons)):
            raise ValueError(f"Output must be outside the original data: {path}")
    if not pc.is_dir() or not os.environ.get("PORT_ROOT"):
        raise ValueError("Supply --pc and set PORT_ROOT to the host port source")
    romfs = work / "romfs"
    square = output / "3ds/SquareData/v2/square.bin"
    required = [square, romfs / "sight.bin", romfs / "wide.bin", romfs / "paving.bin"]
    if reuse_grids is None:
        required.extend(
            work / "field" / (name + grids.SUFFIX) for name in ("setup", "shell", "skid")
        )
        required.extend(romfs / "grids/1" / car / "field.bin" for car in grids.CARS)
        required.extend(grids.FIELD / name for name in ("models.py", "reduced.py"))
    for path in required:
        if not path.is_file():
            raise FileNotFoundError(f"Run the pack, field and Olympic stages first: {path}")
    port = ROOT / "port"
    rows = slots(port / "league.h")
    names = archive.catalog(port / "routes30.inc")
    if reuse_grids is not None:
        archive.validate_cache(names, reuse_grids)
    archive.load_lz4()
    scratch = work / "roads"
    scratch.mkdir(exist_ok=True)
    print("Building road converters", flush=True)
    with ThreadPoolExecutor(2) as pool:
        *_, gear = pool.map(
            lambda name: compile_host(scratch, name),
            ("land", "hud", "keep", "sky", "square30", "gear"),
        )
    index = worlds.generate_worlds(pc, scratch, romfs, square, rows, 2)
    if index != (ROOT / "uv33.inc").read_text("ascii").splitlines():
        raise ValueError("Generated UV offsets do not match uv33.inc")
    archive.validate_romfs(romfs)
    if reuse_grids is None:
        grids.generate_grids(pc, work, scratch, rows, 4)
    grid_root = reuse_grids or work / "worlds"

    def source(name):
        return (scratch / "data" if name.count("/") == 1 else grid_root) / name

    destination = output / "3ds/UGCareer31"
    print("Packing and reading back road data", flush=True)
    archive.assemble(names, source, destination, work, gear)


def main():
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("pc", "addons", "output", "work"):
        parser.add_argument("--" + option, required=True, type=lambda path: Path(path).resolve())
    parser.add_argument(
        "--reuse-grids",
        type=lambda path: Path(path).resolve(),
        help="Verify and reuse a previous WORK/worlds directory",
    )
    prepare(**vars(parser.parse_args()))


if __name__ == "__main__":
    main()
