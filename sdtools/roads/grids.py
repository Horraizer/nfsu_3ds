"""Generate the internal grid files of roads30 using the field converters."""

import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

CARS = ("CIVIC", "GOLF", "MIATA", "NEON", "PEUGOT")
FIELD = Path(__file__).resolve().parent.parent / "field"
SUFFIX = ".exe" if sys.platform == "win32" else ""


def grid(pc, work, scratch, row, car):
    event, rnd, key, _, track, racers, *_ = row
    programs = work / "field"
    env = dict(os.environ, GRID_RACERS=str(racers))
    destination = work / "worlds" / str(key)
    if track >= 1300:
        subprocess.run(
            [programs / ("skid" + SUFFIX), pc, str(event), str(rnd), str(key)],
            cwd=work,
            check=True,
            stdout=subprocess.DEVNULL,
        )
        return
    destination = destination / car
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as tmp:
        stage = Path(tmp)
        assets = stage / "romfs"

        def run(*args):
            subprocess.run(args, cwd=stage, env=env, check=True, stdout=subprocess.DEVNULL)

        for difficulty in (0, 2, 1):
            options = ["--physics"] if difficulty != 1 else []
            run(
                programs / ("setup" + SUFFIX),
                pc,
                str(event),
                car,
                str(difficulty),
                str(rnd),
                *options,
            )
            name = "field.bin" if difficulty == 1 else f"field{difficulty}.bin"
            (assets / "field.bin").replace(destination / name)
        for name in ("contact.bin", "world.bin"):
            (assets / name).replace(destination / name)
        if len(list(stage.glob("model*.raw"))) > 1:
            run(sys.executable, "-B", FIELD / "models.py")
            run(sys.executable, "-B", FIELD / "reduced.py")
            run(programs / ("shell" + SUFFIX), str(racers))
            for name in ("cars.bin", "reduced.bin", "shell.bin"):
                (assets / name).replace(destination / name)


def generate_grids(pc, work, scratch, rows, jobs):
    tasks = [
        (row, car) for row in rows if row[0] >= 2 for car in ([None] if row[4] >= 1300 else CARS)
    ]

    def run(task):
        row, car = task
        grid(pc, work, scratch, row, car)
        return row[2], car or "drift"

    with ThreadPoolExecutor(jobs) as pool:
        for n, (key, name) in enumerate(pool.map(run, tasks), 1):
            if n % 10 == 0 or n == len(tasks):
                print(f"Grids {n}/{len(tasks)} at {key}/{name}", flush=True)
