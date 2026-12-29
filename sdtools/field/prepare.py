"""Build the opening grid, car physics, event artwork and moving objects.

Call this stage with a fresh WORK/field. Its results go in WORK/romfs.
The road packer also uses WORK/field/{setup,skid,shell}.exe and calls
models.py and reduced.py with GRID_RACERS set to the event's racer count.
"""

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

import motion

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import editions

SUFFIX = ".exe" if os.name == "nt" else ""
STARTERS = ("CIVIC", "MIATA", "PEUGOT", "NEON", "GOLF")


def run(folder, *command):
    with (folder / "convert.log").open("ab") as log:
        result = subprocess.run(command, cwd=folder, check=False, stdout=log, stderr=subprocess.STDOUT)
    if result.returncode:
        raise RuntimeError(f"{command[0]} failed ({result.returncode}) in {folder}, see convert.log")


def build(base):
    if not os.environ.get("PORT_ROOT"):
        raise ValueError("Set PORT_ROOT to the host port directory with build-release/")
    compiler = shutil.which("g++")
    if not compiler:
        raise ValueError("Add the host g++ and its runtime libraries to PATH")
    port = Path(os.environ["PORT_ROOT"]).resolve(strict=True)
    release = port / "build-release"
    libraries = sorted(release.glob("libnfsu_*.a"))
    if not libraries or not (release / "generated").is_dir():
        raise RuntimeError(f"Build the host Release libraries and headers in {release} first")
    includes = ["-I" + str(p) for p in (port / "include", port / "src", release / "generated")]
    link = ["-Wl,--start-group", *libraries, "-Wl,--end-group"]
    if os.name == "nt":
        link += ["-lwinmm", "-lws2_32", "-lole32", "-luuid"]
    for target in ("setup", "skid", "shell", "engines", "events", "motion"):
        print("Compiling", target, flush=True)
        run(
            base,
            compiler,
            "-std=c++20",
            "-O2",
            "-ffp-contract=off",
            *includes,
            *(["-DUG_EDITION_ACTORS", "-I" + str(base)]
              if target == "engines" and (base / "edition_actors.inc").is_file() else []),
            HERE / (target + ".cpp"),
            "-o",
            target + SUFFIX,
            *([] if target == "shell" else link),
        )


def grid(base, pc, event, car, difficulty, destination):
    folder = base / f"grid-{event}-{car}-{difficulty}"
    folder.mkdir()
    full = event <= 1 and difficulty == 1
    run(
        folder,
        base / ("setup" + SUFFIX),
        pc,
        str(event),
        car,
        str(difficulty),
        "0",
        *([] if full else ["--physics"]),
    )
    result = folder / "romfs"
    if event == 2:
        # Other cars need just the PHQ3 header, vehicle spec, hull and camera.
        with (result / "contact.bin").open("rb") as f:
            data = f.read(900)
        if len(data) != 900 or not data.startswith(b"PHQ3"):
            raise ValueError(f"Invalid showroom contact for {car}")
        (destination / "contact.bin").write_bytes(data)
        (result / "player.bin").rename(destination / "player.bin")
        return
    field = result / "field.bin"
    if field.read_bytes()[:4] != b"DED1":
        raise ValueError(f"Invalid opening field for {car}")
    field.rename(destination / ("field.bin" if full else f"field{difficulty}.bin"))
    if full:
        run(folder, sys.executable, "-B", HERE / "models.py")
        run(folder, sys.executable, "-B", HERE / "reduced.py")
        run(folder, base / ("shell" + SUFFIX), "4")
        for name in ("contact.bin", "cars.bin", "reduced.bin", "shell.bin"):
            (result / name).rename(destination / name)


def convert(base, pc):
    rom = base / "romfs"
    rom.mkdir()
    run(base, base / ("engines" + SUFFIX), pc)
    run(base, base / ("events" + SUFFIX), pc)
    plans = (base / "motion.txt").read_text("ascii").splitlines()
    if len(plans) != 59 or len(list(rom.glob("event*.dat"))) != 140:
        raise ValueError("Incomplete event table")
    print("Building opening grid", flush=True)
    grid(base, pc, 0, "INTEGRA", 1, rom)
    for target in sorted((rom / "grids/1").iterdir()):
        print("Building grid", target.name, flush=True)
        if target.name in STARTERS:
            for difficulty in (1, 0, 2):
                grid(base, pc, 1, target.name, difficulty, target)
        else:
            grid(base, pc, 2, target.name, 1, target)

    animations = rom / "Motion"
    animations.mkdir()
    for plan in plans:
        key, event, rnd = plan.split()
        if not key.isdecimal() or (animations / (key + ".bin")).exists():
            raise ValueError("Invalid motion key")
        print("Building motion", key, flush=True)
        folder = base / ("motion-" + key)
        folder.mkdir()
        run(folder, base / ("motion" + SUFFIX), pc, event, rnd)
        motion.pack(folder, animations / (key + ".vtx"))
        (folder / "motion.bin").rename(animations / (key + ".bin"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("pc", "addons", "output", "work"):
        parser.add_argument("--" + name, type=Path, required=name != "addons")
    parser.add_argument("--edition", choices=editions.BANKS)
    args = parser.parse_args()
    if not __debug__:
        parser.error("Run without -O. The mesh converters use assertions.")
    pc = args.pc.resolve(strict=True)
    work = args.work.resolve()
    base = work / "field"
    rom = work / "romfs"
    inputs = (pc,) if args.addons is None else (pc, args.addons.resolve())
    for root in inputs:
        if base.resolve().is_relative_to(root) or rom.resolve().is_relative_to(root):
            parser.error("Work directories must be outside the source data")
    if base.exists():
        parser.error("Use a fresh work directory. The field stage already exists.")
    if not (pc / "Global/GLOBALB.BUN").is_file():
        parser.error("Expected the PC Underground 1.4 USA installation directory")
    base.mkdir(parents=True)
    os.environ.update(
        TMP=str(base), TEMP=str(base), TMPDIR=str(base), OPENBLAS_NUM_THREADS="1", GRID_RACERS="4"
    )
    if args.edition:
        editions.banks(pc, args.edition)
        (base / "edition_actors.inc").write_bytes(editions.actors(pc, args.edition))
    build(base)
    convert(base, pc)
    staged = base / "romfs"
    files = [f for f in staged.rglob("*") if f.is_file()]
    if len(files) != 421 or any(not f.stat().st_size for f in files):
        raise RuntimeError("Incomplete field export")
    # Other pack stages own siblings in romfs. Never overwrite their data.
    for p in staged.iterdir():
        if (rom / p.name).exists():
            raise FileExistsError(rom / p.name)
    rom.mkdir(exist_ok=True)
    for p in list(staged.iterdir()):
        p.rename(rom / p.name)
    print(f"Prepared {len(files)} field files", flush=True)


if __name__ == "__main__":
    main()
