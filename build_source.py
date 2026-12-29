"""Build the New 3DS application from source on Windows with devkitPro."""
import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import struct
import subprocess
import tempfile
import zlib

from sdtools import editions, m3_files
from sdtools.m3_files import M3_FILES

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


def layout(pc, edition=None):
    # Only indices and offsets enter the executable. Read menu bytes and
    # vehicle audio parameters from the identical banks on the SD card.
    if edition:
        global_b, ingame, menu, first = editions.banks(pc, edition)
    else:
        global_b = checked_bank(pc, "Global/GLOBALB.BUN")
        ingame = checked_bank(pc, "Global/INGAMEB.BUN")
        menu, first = 0x175E0C, 1678864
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
        record = first + i * 3216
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
    files.extend(["sources.txt", "includes.txt", "build_source.py", "BUILD_SOURCE.md",
                  "sdtools/catalog.tsv", "sdtools/m3_files.py", "sdtools/editions.py", "sdtools/normalized.tsv",
                  "sdtools/roads/anchors54.py", "tests50/pack_romfs.py", "tests50/romfs.py"])
    for name in files:
        path = dst / name
        data = (ROOT / name).read_bytes()
        if not name.isascii() or re.search(rb"[^\t\r\n -~]", data):
            raise ValueError("Unexpected non-ASCII source")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    print("Exported", len(files), "source files")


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


def build(pc, sdk, work, jobs, run, routes, edition=None):
    cc = sdk / "devkitARM/bin/arm-none-eabi-g++.exe"
    tools = sdk / "tools/bin"
    ctru = sdk / "libctru"
    units, files = sources()
    (work / "layout50.h").write_bytes(layout(pc, edition))
    for name in files:
        dest = work / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, dest)
    if edition:
        (work / "actors33.inc").write_bytes(editions.actors(pc, edition))
        (work / "marks46.inc").write_bytes(editions.marks(ROOT / "marks46.inc"))
    stage_routes(work, routes)
    defines = [f"-DNFSU_3DS_EDITION={editions.ID[edition]}"] if edition else []
    for name in ("road", "static", "wet"):
        run(tools / "picasso.exe", "-o", name + ".shbin", "shaders/" + name + ".v.pica")

    def compile_one(name):
        obj = Path(name).stem + ".o"
        run(cc, *FLAGS, *defines, "-I.", "-Icore/include", "-Icore/src", "-Iport",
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


def romfs_catalog():
    expected = {}
    with (ROOT / "sdtools/catalog.tsv").open(encoding="ascii", newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            key = row["path"]
            if not key.startswith("romfs/"):
                continue
            name = key[6:]
            size = int(row["size"])
            hashes = {row["sha256"], row["rebuilt_sha256"]} - {"-"}
            if (name in expected or not re.fullmatch(r"[A-Za-z0-9_./-]+", name)
                    or ".." in name or size <= 0 or not hashes
                    or any(not re.fullmatch("[0-9a-f]{64}", h) for h in hashes)):
                raise ValueError("Invalid RomFS catalog entry " + key)
            expected[name] = size, hashes
    if len(expected) != 967 or not M3_FILES.issubset(expected):
        raise ValueError("Incomplete RomFS catalog in sdtools/catalog.tsv")
    return expected


def read_manifest(root, edition):
    report = json.loads((root.parent / "manifest.json").read_text("ascii"))
    if (not isinstance(report, dict) or report.get("edition") != edition
            or report.get("complete") is not True or report.get("errors") != []
            or not isinstance(report.get("files"), dict)):
        raise ValueError(f"Expected a complete {edition or 'pc'} manifest next to romfs/")
    donor = None
    if any("romfs/" + name in report["files"] for name in M3_FILES):
        donor = m3_files.manifest_donor(report["files"], edition)
    # Legacy PC donor manifests predate the explicit donor field.
    if "donor" in report or donor == "ps":
        if not donor or report.get("donor") != donor:
            raise ValueError("Mismatched BMW donor in manifest")
    return report, donor


def pc_catalog(root):
    expected = romfs_catalog()
    if (root.parent / "manifest.json").is_file():
        _, donor = read_manifest(root, None)
    elif any((root / name).exists() for name in M3_FILES):
        # Legacy standalone directories have no report. Select a candidate
        # by audio size, then check ALL three hashes in the packed archive.
        audio = "Addons/M3GTR.audio.bin"
        path = root / audio
        donor = "ps" if path.is_file() and path.stat().st_size != expected[audio][0] else "pc"
    else:
        donor = None
    if not donor:
        return {k: row for k, row in expected.items() if k not in M3_FILES}
    if donor != "pc":
        for name, (size, digest) in m3_files.expected(donor).items():
            expected[name] = size, {digest}
    return expected


def console_catalog(root, edition):
    """Require the complete same-edition manifest written by sdtools/prepare.py."""
    report, donor = read_manifest(root, edition)
    files = report["files"].copy()
    inputs = editions.normalized(edition)
    expected = {}
    with (ROOT / "sdtools/catalog.tsv").open(encoding="ascii", newline="") as stream:
        rows = list(csv.DictReader(stream, delimiter="\t"))
    rows.extend(dict(path=key, source=source) for key, source in editions.EXTRA_OUTPUTS.items())
    for row in rows:
        key = row["path"]
        if not donor and key.removeprefix("romfs/") in M3_FILES:
            continue
        item = files.pop(key, None)
        if (not isinstance(item, dict) or item.get("status") != edition
                or type(item.get("size")) is not int or item["size"] <= 0
                or not isinstance(item.get("sha256"), str)
                or not re.fullmatch("[0-9a-f]{64}", item["sha256"])):
            raise ValueError("Missing or invalid console manifest entry " + key)
        source = row["source"]
        if source.startswith("pc/"):
            name = source[3:]
            source = edition + "/" + name
            if inputs[name] != (item["size"], item["sha256"]):
                raise ValueError("Wrong console input identity " + name)
        if item.get("source") != source:
            raise ValueError("Wrong console build source " + key)
        if key.startswith("romfs/"):
            expected[key[6:]] = item["size"], {item["sha256"]}
    routes = files.pop("3ds/UGCareer31/routes30.bin", None)
    bonus = len(M3_FILES) if donor else 0
    if (files or len(expected) != 965 + bonus or len(report["files"]) != 995 + bonus
            or not isinstance(routes, dict) or routes.get("status") != "index"
            or routes.get("size") != 12 * 5180 or routes.get("source") != "roads"
            or not isinstance(routes.get("sha256"), str)
            or not re.fullmatch("[0-9a-f]{64}", routes["sha256"])):
        raise ValueError("Incomplete console SD manifest")
    return expected


def check_members(root, expected):
    missing = set(expected)
    for path in root.rglob("*"):
        name = path.relative_to(root).as_posix()
        if path.is_symlink() or getattr(path.lstat(), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError("Unexpected RomFS link " + name)
        # A directory in a bonus file's place is not an omitted bonus.
        if path.is_dir() and name not in expected and name not in M3_FILES:
            continue
        if name not in missing or not path.is_file():
            raise ValueError("Unexpected RomFS member " + name)
        if path.stat().st_size != expected[name][0]:
            raise ValueError("Wrong RomFS size for " + name)
        missing.remove(name)
    if missing:
        raise ValueError("Missing RomFS member " + min(missing))
    return expected


def check_archive(path, expected):
    # Hash the actual staged members, once on the host. A file changed or
    # skipped between directory enumeration and mkromfs3ds must fail too.
    remaining = expected.copy()
    with path.open("rb") as archive:
        header = struct.unpack("<10I", archive.read(40))
        if (header[0] != 40 or header[3] + header[4] > header[7]
                or header[7] + header[8] > header[9] or header[9] > path.stat().st_size):
            raise ValueError("Invalid RomFS header")

        def read_table(offset, size):
            archive.seek(offset)
            data = archive.read(size)
            if len(data) != size:
                raise ValueError("Truncated RomFS table")
            return data

        directories = read_table(header[3], header[4])
        files = read_table(header[7], header[8])
        folders = {0: ""}
        cursor = 24  # Root directory has an empty name.
        while cursor < len(directories):
            parent, _, _, _, _, n = struct.unpack_from("<6I", directories, cursor)
            name = directories[cursor + 24:cursor + 24 + n].decode("utf-16le")
            if parent not in folders or not name or "/" in name:
                raise ValueError("Invalid RomFS directory")
            folders[cursor] = folders[parent] + name + "/"
            cursor += 24 + ((n + 3) & ~3)
        if cursor != len(directories):
            raise ValueError("Invalid RomFS directory table")

        cursor = 0
        while cursor < len(files):
            parent, _, start, size, _, n = struct.unpack_from("<2I2Q2I", files, cursor)
            name = files[cursor + 32:cursor + 32 + n].decode("utf-16le")
            if parent not in folders or "/" in name:
                raise ValueError("Invalid RomFS file path")
            key = folders[parent] + name
            if key not in remaining:
                raise ValueError("Unexpected RomFS member " + key)
            length, allowed = remaining.pop(key)
            if length != size:
                raise ValueError("Wrong RomFS size for " + key)
            archive.seek(header[9] + start)
            digest = hashlib.sha256()
            while length:
                block = archive.read(min(length, 1 << 20))
                if not block:
                    raise ValueError("Truncated RomFS member " + key)
                digest.update(block)
                length -= len(block)
            if digest.hexdigest() not in allowed:
                raise ValueError("RomFS SHA-256 mismatch for " + key)
            cursor += 32 + ((n + 3) & ~3)
        if remaining:
            raise ValueError("Missing RomFS member " + min(remaining))
        if cursor != len(files):
            raise ValueError("Invalid RomFS file table")


def pack(root, sdk, work, run, edition=None):
    catalog = console_catalog(root, edition) if edition else pc_catalog(root)
    expected = check_members(root, catalog)
    if edition:
        editions.check_tables(root, edition)
    path = work / ARCHIVE.name
    run(sdk / "tools/bin/mkromfs3ds.exe", root, path.name)
    check_archive(path, expected)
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
    parser.add_argument("--edition", choices=editions.BANKS, help="Use normalized console banks")
    args = parser.parse_args()
    if args.edition and args.export_source:
        parser.error("--edition requires --pc or --pack-romfs")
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
            product = build(root, sdk, work, args.jobs, run, args.routes, args.edition)
        else:
            product = pack(root, sdk, work, run, args.edition)
        product.replace(dst)
        print(dst.name, dst.stat().st_size, "bytes")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, struct.error, subprocess.CalledProcessError) as exc:
        raise SystemExit(str(exc)) from exc
