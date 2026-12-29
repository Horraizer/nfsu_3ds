"""Build the 3DS UI RomFS subset from a local Underground 1.4 USA install."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import textures


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import editions

SWITCH_HINT = (r"Left Stick: Steer   ZR: Accelerate   ZL: Brake   B: Handbrake\n"
               "A: Nitrous   X: Camera   R3: Look Back   +: Pause")
HANDHELD_HINT = (r"Circle Pad: Steer   R or A: Gas   L or B: Brake\n"
                 "Up: Handbrake   Y: Nitrous   START: Pause")


def tool(name):
    path = shutil.which(name)
    if not path:
        raise FileNotFoundError(f"Add {name} to PATH before preparing UI assets")
    return Path(path).resolve()


def build(temp, port, env):
    compiler = tool(os.environ.get("CXX", "g++"))
    release = port/"build-release"
    libraries = sorted(release.glob("libnfsu_*.a"))
    if not libraries:
        raise FileNotFoundError(f"Build the host libraries in {release} first")

    # Keep the host checkout immutable. The patched copy is visible only
    # inside this converter and disappears with the private build directory.
    source = (port/"src/frontend.cpp").read_text("ascii")
    if source.count(SWITCH_HINT) != 1:
        raise ValueError("Unsupported host frontend.cpp control hint")
    (temp/"frontend_3ds.cpp").write_bytes(source.replace(SWITCH_HINT, HANDHELD_HINT).encode("ascii"))

    def compile_unit(stem):
        output = stem + ".o"
        includes = [temp, port/"include", port/"src", release/"generated"]
        command = [compiler, "-std=c++20", "-O2", "-ffp-contract=off",
                   "-Wno-subobject-linkage", *("-I"+str(path) for path in includes),
                   "-c", HERE/(stem+".cpp"), "-o", output]
        subprocess.run(command, cwd=temp, env=env, check=True)
        return output

    print("Building UI converters", flush=True)
    with ThreadPoolExecutor(max_workers=2) as pool:
        objects = list(pool.map(compile_unit, ("frontend", "scene", "hud", "export", "etc")))
    binary = temp/"ui.exe"
    command = [compiler, *objects, "-Wl,--start-group", *libraries, "-Wl,--end-group",
               "-lwinmm", "-lws2_32", "-lole32", "-luuid", "-o", binary]
    subprocess.run(command, cwd=temp, env=env, check=True)
    return binary


def check(folder, expected, *, partial=False):
    for name, digest in expected.items():
        if partial and name == "eddie.etc":
            continue
        with (folder/name).open("rb") as stream:
            actual = hashlib.file_digest(stream, "sha256").hexdigest()
        if not (folder/name).stat().st_size:
            raise ValueError(f"Empty UI file {name}")
        if digest is not None and actual != digest:
            hint = " Use LZ4 1.9.4." if name == "book33.bin" else ""
            raise ValueError(f"{name} differs from the 3DS build ({actual}).{hint}")


def convert(temp, pc, port, expected, edition=None):
    env = dict(os.environ, TMP=str(temp), TEMP=str(temp), TMPDIR=str(temp))
    ffmpeg = tool("ffmpeg")
    lz4 = ct.CDLL(str(tool("lz4-1.dll")))
    lz4.LZ4_compress_HC.argtypes = (ct.c_char_p, ct.c_void_p, ct.c_int, ct.c_int, ct.c_int)
    (temp/"romfs/loading").mkdir(parents=True)
    binary = build(temp, port, env)
    subprocess.run([binary, "--extract", pc], cwd=temp, env=env, check=True)
    textures.icons(temp)
    textures.covers(temp, lz4, edition)
    textures.room(temp)
    check(temp/"romfs", expected, partial=True)

    subprocess.run([binary, "--render", pc], cwd=temp, env=env, check=True)
    subprocess.run([ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error",
                    "-f", "rawvideo", "-pixel_format", "rgba", "-video_size", "1280x720",
                    "-i", "skyline.rgba", "-vf", "crop=1200:720,scale=400:240:flags=area",
                    "-pix_fmt", "rgb24", "-f", "rawvideo", "sky.rgb"],
                   cwd=temp, env=env, check=True)
    subprocess.run([binary, "--encode"], cwd=temp, env=env, check=True)
    check(temp/"romfs", expected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("pc", "addons", "output", "work"):
        parser.add_argument("--"+name, type=Path, required=name != "addons")
    parser.add_argument("--edition", choices=editions.ID)
    args = parser.parse_args()
    if not os.environ.get("PORT_ROOT"):
        parser.error("set PORT_ROOT to the host port source tree")
    port = Path(os.environ["PORT_ROOT"]).resolve(strict=True)
    pc = args.pc.resolve(strict=True)
    if args.edition:
        editions.banks(pc, args.edition)
    work = args.work.resolve()
    # M3 instruments come from the port handling table. This subset needs
    # no external SD files and does not read or write the supplied addons.
    inputs = (pc,) if args.addons is None else (pc, args.addons.resolve())
    dest = work/"romfs"
    for path in (work, dest, dest/"loading"):
        if any(path.resolve().is_relative_to(root) for root in inputs):
            parser.error("keep --work outside the game and addons directories")
        if path.resolve() != path:
            parser.error(f"unexpected output redirection at {path}")
    if not (pc/"Global/GLOBALB.BUN").is_file():
        parser.error("--pc must point to the Underground installation directory")

    manifest = (HERE/"outputs.sha256").read_text("ascii")
    expected = {}
    for line in manifest.splitlines():
        digest, name = line.split()
        if Path(name).parent not in (Path("."), Path("loading")) or name in expected:
            raise ValueError(f"Invalid UI output name {name}")
        expected[name] = None if args.edition else digest
    if len(expected) != 38:
        raise ValueError("Incomplete UI manifest")

    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ui-", dir=work) as scratch:
        temp = Path(scratch)
        convert(temp, pc, port, expected, args.edition)
        if args.addons is None:
            # The shared exporter also renders a gauge from the handling table.
            # Keep it in the temporary directory when the car is unavailable.
            del expected["hud-M3GTR.bin"]
        # Publish only verified files, preserving all other RomFS producers.
        (dest/"loading").mkdir(parents=True, exist_ok=True)
        for name in expected:
            (temp/"romfs"/name).replace(dest/name)
    print(f"Verified and installed {len(expected)} UI files in {dest}", flush=True)


if __name__ == "__main__":
    main()
