"""Build the 3DS garage assets using a local PC installation and host port."""

import argparse
import hashlib
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import archives
import art
import lamps
import m3
import model

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent))
import editions
import m3_files


def compile_tools(port, work):
    build = port / "build-release"
    libs = sorted(build.glob("libnfsu_*.a"))
    if not libs or not (port / "src/frontend.cpp").is_file():
        raise RuntimeError(
            "PORT_ROOT must contain the host sources and build-release libraries"
        )
    cxx = os.environ.get("CXX", "g++")
    winlibs = ["-lwinmm", "-lws2_32", "-lole32", "-luuid"] if os.name == "nt" else []
    for name in ("parts", "rear", "layers", "brands", "marks"):
        source = ROOT / "marks46.cpp" if name == "marks" else HERE / (name + ".cpp")
        print("Compiling", source.name, flush=True)
        command = [
            cxx,
            "-std=c++20",
            "-O2",
            "-I",
            port / "include",
            "-I",
            port / "src",
            "-I",
            build / "generated",
        ]
        if name == "brands":
            command.append("-Wno-subobject-linkage")
        command += [source, "-o", work / (name + ".exe")]
        if name != "rear":
            command += ["-Wl,--start-group", *libs, "-Wl,--end-group", *winlibs]
        subprocess.run(command, cwd=work, check=True)


def convert_car(work, pc, name, keys, vinyls):
    raw = work / name
    raw.mkdir()
    shop = work / "romfs/shop" / name
    shop.mkdir()
    parts = [work / "parts.exe", pc, name]
    subprocess.run([*parts, "body", *map(str, vinyls)], cwd=raw, check=True)
    (shop / "cars.bin").write_bytes(model.body(raw))
    art.vinyls(raw, shop, vinyls)
    # Visibility depends on the base body geometry, before replacing lamp textures.
    subprocess.run([work / "rear.exe", shop], cwd=raw, check=True)
    subprocess.run([*parts, "wheels"], cwd=raw, check=True)
    archives.pack_wheels(raw, keys)
    print("Packed", name, flush=True)


def convert(pc, addons, port, work, edition=None):
    cars = sorted(
        set(re.findall(r'\{"([A-Z0-9]+)"', (ROOT / "body33.inc").read_text("ascii")))
    )
    keys = [
        int(row.rstrip("u,"))
        for row in (ROOT / "hubs33.inc").read_text("ascii").splitlines()
    ]
    vinyls = sorted(
        {
            int(k)
            for k in re.findall(
                r"\{31,(\d+)u\}", (ROOT / "fitment.h").read_text("ascii")
            )
        }
    )
    assert len(cars) == 20 and len(vinyls) == 11
    assert len(keys) == 492 and keys == sorted(set(keys))
    archives.library()
    compile_tools(port, work)
    romfs = work / "romfs"
    (romfs / "shop").mkdir(parents=True)
    jobs = int(os.environ.get("CAR_JOBS", min(os.cpu_count() or 1, 4)))
    with ProcessPoolExecutor(max_workers=jobs) as pool:
        tasks = [pool.submit(convert_car, work, pc, car, keys, vinyls) for car in cars]
        for task in tasks:
            task.result()
    if addons is not None:
        m3.build(addons, work / "SUPRA", romfs / "shop/M3GTR")
    lamps.generate(ROOT, work, romfs, cars, edition)
    archives.hubs(work, romfs, cars, keys)
    subprocess.run([work / "brands.exe", pc], cwd=work, check=True)
    art.manufacturers(work / "symbols.raw", romfs / "brands35.bin")
    subprocess.run([work / "marks.exe", pc, work / "raw"], cwd=work, check=True)
    art.decals(work / "raw", work, romfs, cars, edition)
    layers = work / "layers"
    layers.mkdir()
    subprocess.run([work / "layers.exe", pc], cwd=layers, check=True)
    archives.films(ROOT, layers, romfs, edition)
    return romfs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pc", type=Path, required=True)
    parser.add_argument("--edition", choices=editions.ID)
    parser.add_argument("--addons", type=Path)
    parser.add_argument(
        "--output",
        type=Path,
        required=True,
        help="Shared SD staging root. This converter produces only RomFS files.",
    )
    parser.add_argument("--work", type=Path, required=True)
    args = parser.parse_args()
    if not __debug__:
        parser.error("Run Python without -O to enable format checks")
    pc, work = args.pc.resolve(), args.work.resolve()
    addons = args.addons.resolve() if args.addons is not None else None
    port = Path(os.environ.get("PORT_ROOT", ROOT)).resolve()
    # Check the source revision and the complete add-on before writing.
    inputs = {
        pc
        / "Global/GLOBALB.BUN": "39df38fac2be7ca0f0d0a92e0113caaeda5b1c60e14436c612b3d0874afc8db9",
    }
    if args.edition:
        inputs[pc / "Global/GLOBALB.BUN"] = editions.BANKS[args.edition][0]
    if addons is not None:
        try:
            donor = m3_files.identify(addons, args.edition)
        except ValueError as exc:
            parser.error(str(exc))
    for path, digest in inputs.items():
        if not path.is_file():
            parser.error(f"Missing input {path}")
        with path.open("rb") as file:
            if hashlib.file_digest(file, "sha256").hexdigest() != digest:
                parser.error(f"Unexpected input {path}")
    dest = (work / "romfs").resolve()
    for path in (work, dest):
        if path.is_relative_to(pc) or (addons is not None and path.is_relative_to(addons)):
            parser.error("--work must be outside the input directories")
    for name in (
        "shop",
        "marks",
        "layers33.bin",
        "styles.bin",
        "brands35.bin",
        "lamp39.bin",
        "hubs35.bin",
    ):
        if (dest / name).exists() or (dest / name).is_symlink():
            parser.error(f"Use a fresh --work directory. Already exists: {dest / name}")
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work, prefix="cars-") as scratch:
        tmp = Path(scratch).resolve()
        if tmp.parent != work:
            raise RuntimeError("Unexpected scratch location")
        romfs = convert(pc, addons, port, tmp, args.edition)
        if addons is not None:
            car = romfs / m3_files.CAR
            size, sha = m3_files.expected(donor, args.edition)[m3_files.CAR]
            if car.stat().st_size != size or hashlib.sha256(car.read_bytes()).hexdigest() != sha:
                raise ValueError(f"Unexpected BMW model for {donor} and {args.edition or 'pc'}")
        files = [p for p in romfs.rglob("*") if p.is_file()]
        expected = 326 if addons is None else 327
        assert len(files) == expected and all(p.stat().st_size for p in files)
        if args.edition:
            (tmp / "lamp39.json").rename(work / "lamp39.json")
        dest.mkdir(exist_ok=True)
        for item in romfs.iterdir():
            target = dest / item.name
            if target.exists() or target.is_symlink():
                raise FileExistsError(
                    f"Use a fresh --work directory. Already exists: {target}"
                )
        for item in list(romfs.iterdir()):
            item.rename(dest / item.name)
    print(f"Garage ready, {len(files)} files in {dest}", flush=True)


if __name__ == "__main__":
    main()
