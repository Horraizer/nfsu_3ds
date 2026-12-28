"""Build the New 3DS application from source on Windows with devkitPro."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import zlib

ROOT = Path(__file__).resolve().parent
GAME = "UGCareer50.3dsx"
TITLE = "UG Career 50"
ARCHIVE = Path("3ds/UGData/career50.romfs")
FLAGS = """
-specs=3dsx.specs -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
-mfpu=vfp -DARM11 -D__3DS__ -DNDEBUG -O3 -ffp-contract=off -fno-fast-math
-ffunction-sections -fdata-sections -fno-rtti -fno-char8_t -std=gnu++20
-fmax-errors=6 -Wno-psabi
""".split()
BANKS = {
    "Global/GLOBALB.BUN": "39df38fac2be7ca0f0d0a92e0113caaeda5b1c60e14436c612b3d0874afc8db9",
    "Global/INGAMEB.BUN": "044724ab4c167831587e80f29961a1e7d8404c9dd5266533f3563c555a997299",
}


def sdk_path(option):
    if option:
        paths = [option]
    else:
        paths = [Path(os.environ["DEVKITPRO"])] if os.environ.get("DEVKITPRO") else []
        compiler = shutil.which("arm-none-eabi-g++")
        if compiler:
            paths.append(Path(compiler).parents[2])
        paths.append(Path("C:/devkitPro"))
    for sdk in paths:
        if (sdk / "tools/bin/3dsxtool.exe").is_file():
            return sdk.resolve()
    raise ValueError("Set DEVKITPRO or --devkitpro to the Windows devkitPro folder")


def checked_bank(pc, name):
    data = (pc / name).read_bytes()
    if hashlib.sha256(data).hexdigest() != BANKS[name]:
        raise ValueError("Expected the PC 1.4 USA version of " + name)
    return data


def layout(pc):
    # Only indices and offsets enter the executable. Read menu bytes and
    # vehicle audio parameters from the identical banks on the SD card.
    global_b = checked_bank(pc, "Global/GLOBALB.BUN")
    ingame = checked_bank(pc, "Global/INGAMEB.BUN")
    menu = 0x175E0C
    size, = struct.unpack_from("<I", ingame, menu + 12)
    if ingame[menu:menu + 4] != b"JDLZ" or not 16 < size <= len(ingame) - menu:
        raise ValueError("Invalid menu layout")
    lines = [
        "#pragma once", "namespace layout50 {",
        "inline constexpr unsigned menu_offset=%d,menu_size=%d;" % (menu, size),
        "struct Car {const char* name;unsigned offset;};",
        "inline constexpr Car turbos[]={",
    ]
    for i in range(20):
        record = 1678864 + i * 3216
        car = global_b[record:record + 16].split(b"\0")[0].decode("ascii")
        if not re.fullmatch("[A-Z0-9]+", car):
            raise ValueError("Invalid car record")
        lines.append(' {"%s",%d},' % (car, record + 0x9C0))
    return ("\n".join(lines) + "\n};\n}\n").encode("ascii")


def icon():
    # Original road emblem. PNG scanlines use filter 0 and RGB8.
    def chunk(name, body):
        return (struct.pack(">I", len(body)) + name + body
                + struct.pack(">I", zlib.crc32(name + body)))

    pixels = bytearray()
    for y in range(48):
        pixels.append(0)
        for x in range(48):
            rgb = (12, 21 + y, 45 + y)
            if (x - 27)**2 + (y - 19)**2 < 12**2:
                rgb = (251, 176, 53)
            if y >= 23:
                dx = abs(x - (26 - (y - 23) // 4))
                rgb = (18, 24, 32)
                if abs(dx - (3 + (y - 23) * 3 // 4)) < 2:
                    rgb = (50, 206, 231)
                elif dx < 2 and y in (*range(25, 29), *range(34, 42)):
                    rgb = (246, 240, 209)
            pixels.extend(rgb)
    header = struct.pack(">2I5B", 48, 48, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(pixels)) + chunk(b"IEND", b""))


def read_routes(path):
    # The road builder can produce different compressed page boundaries.
    # Parse the data and regenerate the initializer. Never compile text
    # from the SD staging directory as C++.
    records = []
    end = None
    for line in path.read_text("ascii").splitlines():
        match = re.fullmatch(r'\{"([a-zA-Z0-9_./-]+)",(\d+)u,(\d+)u,(\d+)u\},', line)
        if not match:
            raise ValueError("Malformed road directory row")
        key = match[1]
        length, start, count = map(int, match.groups()[1:])
        if (not 0 < length < 2**31 or not 0 < count <= min(65535, length) or not start
                or (records and key <= records[-1][0]) or (end is not None and start != end)):
            raise ValueError("Invalid road directory entry " + key)
        end = start + count * 12
        if end >= 2**32:
            raise ValueError("Road archive exceeds 32-bit offsets")
        records.append((key, length, start, count))
    if not records:
        raise ValueError("Empty road directory")
    return records


def stage_routes(work, replacement):
    target = work / "port/routes30.inc"
    base = read_routes(target)
    if replacement is None:
        return
    records = read_routes(replacement)
    if [row[0] for row in records] != [row[0] for row in base]:
        raise ValueError("Rebuilt road directory has a different file list")
    rows = ['{"%s",%du,%du,%du},\n' % row for row in records]
    target.write_bytes("".join(rows).encode("ascii"))


def sources():
    units = (ROOT / "sources.txt").read_text("ascii").splitlines()
    if not units or len(set(units)) != len(units):
        raise ValueError("Empty or duplicate source in sources.txt")
    for name in units:
        if not re.fullmatch(r"(?:[A-Za-z0-9_]+/)*[A-Za-z0-9_]+\.(?:cpp|s)", name):
            raise ValueError("Invalid source in sources.txt: " + name)
    files = (ROOT / "includes.txt").read_text("ascii").splitlines()
    for name in files:
        if not re.fullmatch(r"(?:[A-Za-z0-9_]+/)*[A-Za-z0-9_]+(?:\.v)?\.(?:h|inc|cpp|pica)", name):
            raise ValueError("Invalid dependency in includes.txt: " + name)
    return units, units + files


def export_source(dst):
    _, files = sources()
    dst.mkdir(parents=True)
    for name in files + ["sources.txt", "includes.txt", "build_source.py", "BUILD_SOURCE.md"]:
        path = dst / name
        data = (ROOT / name).read_bytes()
        if not name.isascii() or re.search(rb"[^\t\r\n -~]", data):
            raise ValueError("Unexpected non-ASCII source")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    print("Exported", len(files) + 4, "source files")


def verify(path):
    game = path.read_bytes()
    if len(game) < 44 or game[:4] != b"3DSX":
        raise ValueError("Missing 3DSX header")
    at, size, romfs = struct.unpack_from("<III", game, 32)
    if (romfs or not at or size != 0x36C0 or at + size > len(game)
            or game[at:at + 4] != b"SMDH"
            or TITLE.encode("utf-16le") not in game[at:at + size]):
        raise ValueError("Invalid 3DSX application metadata")
    for marker in (b"roads30.bin", b"routes30.bin", b"career50.romfs", b"ug-launch.log",
                   b"romfs:/styles.bin", b"romfs:/uv33.bin", b"cue32.bin"):
        if marker not in game:
            raise ValueError("Missing game path " + marker.decode())
    for marker in (b"ug-flow.log", b"UGCareer31.3dsx", b"reward:/"):
        if marker in game:
            raise ValueError("Legacy or probe path " + marker.decode())


def build(pc, sdk, work, jobs, run, routes):
    cc = sdk / "devkitARM/bin/arm-none-eabi-g++.exe"
    tools = sdk / "tools/bin"
    ctru = sdk / "libctru"
    units, files = sources()
    (work / "layout50.h").write_bytes(layout(pc))
    for name in files:
        dest = work / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, dest)
    stage_routes(work, routes)
    for name in ("road", "static", "wet"):
        run(tools / "picasso.exe", "-o", name + ".shbin", "shaders/" + name + ".v.pica")

    def compile_one(name):
        obj = Path(name).stem + ".o"
        run(cc, *FLAGS, "-I.", "-Icore/include", "-Icore/src", "-Iport",
            "-I" + (ctru / "include").as_posix(), "-Wno-subobject-linkage",
            "-c", name, "-o", obj)
        if (work / obj).stat().st_size == 0:
            raise ValueError("Empty compiler output for " + name)
        return obj

    if len({Path(u).stem.lower() for u in units}) != len(units):
        raise ValueError("Object name collision")
    print("Compiling", len(units), "units in a clean directory", flush=True)
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        objects = list(pool.map(compile_one, units))
    run(cc, *FLAGS, "-L" + (ctru / "lib").as_posix(), *objects,
        "-Wl,--wrap=__system_allocateHeaps", "-Wl,--gc-sections",
        "-lcitro2d", "-lcitro3d", "-lctru", "-lm", "-o", "launch.elf")
    (work / "icon.png").write_bytes(icon())
    run(tools / "smdhtool.exe", "--create", TITLE, "New 3DS", "Homebrew", "icon.png", "launch.smdh")
    run(tools / "3dsxtool.exe", "launch.elf", GAME, "--smdh=launch.smdh")
    verify(work / GAME)
    return work / GAME


def pack(root, sdk, work, run):
    for name in BANKS:
        checked_bank(root, name)
    for name in ("cue32.bin", "uv33.bin", "styles.bin", "shop/M3GTR/cars.bin",
                 "Sound/NOS/Nitrous_01_MB.abk", "Sound/SKIDS/SKID_PAV2_MB.abk"):
        if not (root / name).stat().st_size:
            raise ValueError("Empty runtime input " + name)
    if len(list((root / "marks").glob("*.bin"))) != 21:
        raise ValueError("Expected 21 mark files")
    path = work / ARCHIVE.name
    run(sdk / "tools/bin/mkromfs3ds.exe", root, path.name)
    with path.open("rb") as f:
        if f.read(4) != struct.pack("<I", 40):
            raise ValueError("Missing RomFS header")
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--pc", type=Path, help="PC 1.4 USA installation root")
    mode.add_argument("--pack-romfs", type=Path, help="pack a prepared runtime directory only")
    mode.add_argument("--export-source", action="store_true", help="copy only game sources to a fresh folder")
    parser.add_argument("--routes", type=Path, help="routes30.inc from a fresh SD data build")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--devkitpro", type=Path, help="Windows SDK directory")
    parser.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1))
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    if args.routes and not args.pc:
        parser.error("--routes is an option for --pc")
    if args.export_source:
        export_source(args.output)
        return
    sdk = sdk_path(args.devkitpro)
    root = (args.pc or args.pack_romfs).resolve(strict=True)
    dst = (args.output / (GAME if args.pc else ARCHIVE)).resolve()
    if root == dst or root in dst.parents:
        parser.error("Use an output directory outside the input tree")
    dst.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dst.parent, prefix="ug50-") as folder:
        work = Path(folder)
        env = dict(os.environ, DEVKITPRO=sdk.as_posix(), DEVKITARM=(sdk / "devkitARM").as_posix(),
                   TEMP=folder, TMP=folder, TMPDIR=folder)
        env["PATH"] = os.pathsep.join((str(sdk / "devkitARM/bin"), str(sdk / "tools/bin"), env["PATH"]))

        def run(*command):
            subprocess.run(command, cwd=work, env=env, check=True)

        if args.pc:
            product = build(root, sdk, work, args.jobs, run, args.routes)
        else:
            product = pack(root, sdk, work, run)
        product.replace(dst)
        print(dst.name, dst.stat().st_size, "bytes")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        raise SystemExit(str(exc)) from exc
