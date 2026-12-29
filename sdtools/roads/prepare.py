"""Build the complete 3DS road data after the field and Olympic stages."""

import argparse
import os
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# Linear algebra inside the geometry and vehicle packers should not start
# nested pools. The outer loop already processes several jobs at once.
os.environ["OPENBLAS_NUM_THREADS"] = "1"
os.environ["OMP_NUM_THREADS"] = "3"

import archive
import grids
import lamps
import worlds
from host import SOURCE, compile_host

ROOT = SOURCE.parents[1]
sys.path.insert(0, str(SOURCE.parent))
import editions


def slots(path):
    pattern = r"\{(\d+,\d+,\d+,\d+,\d+,\d+,\d+,-?\d+,-?\d+,\d+)\}"
    rows = [tuple(map(int, s.split(","))) for s in re.findall(pattern, path.read_text("ascii"))]
    if len(rows) != 139 or len({r[2] for r in rows}) != len(rows):
        raise ValueError(f"Unexpected event table in {path}")
    return rows


def append_uv_index(path, index, world_groups_by_key=None):
    pages = []
    for line in index:
        match = re.fullmatch(r"\{(\d+),(\d+),(\d+),(\d+),(\d+)\},", line)
        if not match:
            raise ValueError("Invalid UV page")
        pages.append(tuple(map(int, match.groups())))
    editions.check_uv_index(pages, path.stat().st_size, world_groups_by_key)
    directory = b"".join(editions.UV_PAGE.pack(*page) for page in pages)
    with path.open("ab") as stream:
        stream.write(directory)
        stream.write(struct.pack("<I4s", len(pages), b"UV54"))


def road_groups(data, names):
    result = {}
    for name in names:
        if name.endswith("/square.bin"):
            key = int(name.split("/")[0])
            groups = editions.world_groups(data / name, custom=True)
            # Drift 3 retains the legacy mesh but loads its new mesh from 30.
            if key != 3:
                result[3 if key == 30 else key] = groups
    return result


def check_actor_lists(links, entries, lists):
    for (road, path), line in zip(entries, lists, strict=True):
        count, *values = map(int, line.split())
        if len(values) != 3 * count:
            raise ValueError(f"Invalid actor list for road {road} in {path}")
        for i in range(0, len(values), 3):
            section, instance, model = values[i:i + 3]
            if (road, section, instance, model) not in links:
                raise ValueError(
                    f"Missing props54.bin link for road {road} in {path}: "
                    f"section {section}, instance {instance}, model {model}. "
                    "Rebuild the scenery table from the matching road meshes."
                )


def check_grid_actors(scratch, romfs, square, grid_root, rows, names, edition):
    import anchors54

    # An internally valid directory may still omit a restored actor. Cover
    # every grid, including drift and the opening to which the SD file belongs.
    path = romfs / "props54.bin"
    anchors54.validate(path, edition)
    data = path.read_bytes()
    _, _, count = anchors54.HEADER.unpack_from(data)
    start = anchors54.HEADER.size
    end = start + count * anchors54.DIRECTORY.size
    links = set()
    for road, pos, fixed, streams, *_ in anchors54.DIRECTORY.iter_unpack(data[start:end]):
        for fmt, size in ((anchors54.ROW, fixed), (anchors54.STREAM, streams)):
            stop = pos + size * fmt.size
            for key, section, instance, _, model, *_ in fmt.iter_unpack(data[pos:stop]):
                links.add((key, section, instance, model))
            pos = stop

    roads = {row[2]: row[3] for row in rows}
    entries = [(roads[0], square.with_name("world.bin"))]
    for name in names:
        if name.endswith("/world.bin"):
            grid = int(name.split("/")[0])
            entries.append((roads[grid], grid_root / name))
    reader = compile_host(scratch, "actors54")
    result = subprocess.run(
        [reader], input="".join(f"{p}\n" for _, p in entries), stdout=subprocess.PIPE,
        text=True, encoding="ascii", check=True,
    )
    check_actor_lists(links, entries, result.stdout.splitlines())
    print(f"Verified moving scenery for {len(entries)} world files", flush=True)


def prepare(pc, addons, output, work, reuse_grids=None, edition=None):
    if edition:
        if reuse_grids:
            raise ValueError("Console grids require a fresh same-edition build")
        editions.banks(pc, edition)
        os.environ["OMP_NUM_THREADS"] = "1"
    for path in (work, output):
        if any(path.is_relative_to(root) for root in (pc, addons) if root is not None):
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
    if edition:
        editions.world_groups(square, custom=False)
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
    if edition:
        import anchors54

        append_uv_index(romfs / "uv33.bin", index, road_groups(scratch / "data", names))
        anchors54.build(pc, scratch, romfs, square, edition)
    elif index != (ROOT / "uv33.inc").read_text("ascii").splitlines():
        raise ValueError("Generated UV offsets do not match uv33.inc")
    archive.validate_romfs(romfs, edition)
    if reuse_grids is None:
        grids.generate_grids(pc, work, scratch, rows, 2 if edition else 4)
    grid_root = reuse_grids or work / "worlds"
    if edition:
        check_grid_actors(scratch, romfs, square, grid_root, rows, names, edition)
        lamps.finish(work)

    def source(name):
        return (scratch / "data" if name.count("/") == 1 else grid_root) / name

    destination = output / "3ds/UGCareer31"
    print("Packing and reading back road data", flush=True)
    archive.assemble(names, source, destination, work, gear, edition)


def main():
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("pc", "addons", "output", "work"):
        parser.add_argument("--" + option, required=option != "addons",
                            type=lambda path: Path(path).resolve())
    parser.add_argument(
        "--reuse-grids",
        type=lambda path: Path(path).resolve(),
        help="Verify and reuse a previous WORK/worlds directory",
    )
    parser.add_argument("--edition", choices=editions.ID)
    prepare(**vars(parser.parse_args()))


if __name__ == "__main__":
    main()
