"""Assemble the independent per-track survey and visibility stages."""

import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import detail
import far
import layout
import olympic
import signs
import uv
from host import SOURCE

SUFFIX = ".exe" if sys.platform == "win32" else ""


def lights(path, key):
    values = [
        struct.pack("<6f", *map(float, line.split()[1:]))
        for line in path.read_text("ascii").splitlines()
        if line.startswith("C ")
    ]
    assert values and len(values) <= 1024
    # Early worlds use a fixed 311-lamp array, zero-filled after the last light.
    data = b"".join(values)
    if key in (2, 3, 4, 8, 62, 92):
        data = data[:7464].ljust(7464, b"\x00")
    return data


def export_one(pc, scratch, romfs, square, roads, opposite, key):
    # Only the final data and small UV patches survive each survey. In
    # particular, avoid retaining several GB of raw vertices for every track.
    with tempfile.TemporaryDirectory(dir=scratch) as staging:
        here = Path(staging)
        current = here / f"track{key}"
        row = roads[key]
        target = scratch / "data" / str(30 if key == 3 else key)
        if key != 1:
            target.mkdir(parents=True, exist_ok=True)

        def run(name, cwd, *args):
            cmd = [scratch / (name + SUFFIX)]
            if name in ("pack", "paving"):
                cmd = [sys.executable, "-B", SOURCE / (name + ".py")]
            subprocess.run([*cmd, *map(str, args)], cwd=cwd, check=True, stdout=subprocess.DEVNULL)

        def survey(where, slot):
            where.mkdir(parents=True)
            run("land", where, pc, *slot[:2])
            if where != current or key == 1:
                return
            run("pack", where, *slot[-3:])
            run("paving", where)

        survey(current, row)
        if key == 1:
            (here / "romfs").mkdir()
            for filename in ("sight.bin", "wide.bin"):
                shutil.copyfile(romfs / filename, here / "romfs" / filename)
            run("square30", here, square)
            olympic.index(here, romfs)
        else:
            world = here / "worlds" / str(key)
            world.parent.mkdir()
            (current / "romfs").rename(world)
            if row[4] < 1300:
                (here / "romfs/sight").mkdir(parents=True)
                run("keep", here, key)
                run("sky", here, key)
                name = f"{key}.bin"
                (here / "romfs/sight" / name).replace(romfs / "sight" / name)

            layout.localize(here, key)
            far.encode(here, key, roads)
            if row[4] < 1300:
                (world / "sky.bin").replace(target / "sky.bin")
            mesh = here / "wide/worlds" / str(key) / "square.bin"
            paving = here / "local/worlds" / str(key) / "paving.bin"
            detail.build(int(target.name), romfs, mesh, paving)
            patch = uv.patches(mesh, current, paving)
            (target / "lights.bin").write_bytes(lights(current / "night.txt", key))
            (world / "roadlights.bin").replace(target / "roadlights.bin")
            if not 1200 <= row[4] < 1300:
                (current / "romfs").mkdir()
                run("hud", current, pc, row[4])
                hud = scratch / "data" / str(key) / "hud.dat"
                hud.parent.mkdir(exist_ok=True)
                (current / "romfs/hud.dat").replace(hud)

        if key in opposite:
            survey(here / "alternate31" / str(key), opposite[key])
            signs.generate(here, key, romfs / "dir31", square, roads)

        if key == 1:
            return None
        mesh.replace(target / "square.bin")
        paving.replace(target / "paving.bin")
        if key == 3:
            # Drift event 3 has two separate archive prefixes. The player
            # uses 30 for the new mesh but the original 3 entries remain.
            old = scratch / "data/3"
            where = here / "legacy"
            where.mkdir()
            run("land", where, pc, *row[:2], "legacy")
            run("pack", where, *row[-3:], "legacy")
            run("paving", where)
            raw = where / "worlds/3"
            raw.parent.mkdir()
            (where / "romfs").rename(raw)
            layout.localize(where, 3, legacy=True)
            (raw / "roadlights.bin").replace(old / "roadlights.bin")
            for filename in ("square.bin", "paving.bin"):
                (where / "local/worlds/3" / filename).replace(old / filename)
            shutil.copyfile(target / "lights.bin", old / "lights.bin")
        return patch


def generate_worlds(pc, scratch, romfs, square, slots, jobs):
    roads = {}
    opposite = {}
    for row in slots:
        if row[0]:
            key = row[3]
            first = roads.setdefault(key, row)
            if first[6] != row[6]:
                opposite.setdefault(key, row)
    for name in ("sight", "dir31", "detail40"):
        (romfs / name).mkdir(parents=True, exist_ok=True)

    def generate(key):
        result = export_one(pc, scratch, romfs, square, roads, opposite, key)
        print(f"Surveyed world {key}", flush=True)
        return result

    keys = sorted(roads, key=str)
    index = []
    with ThreadPoolExecutor(jobs) as pool, (romfs / "uv33.bin").open("wb") as f:
        for key, result in zip(keys, pool.map(generate, keys)):
            if result:
                count, vertices, batches, data = result
                index.append(f"{{{key},{f.tell()},{count},{vertices},{batches}}},")
                f.write(data)
    return index
