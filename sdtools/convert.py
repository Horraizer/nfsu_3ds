"""Build the small desktop exporters used by the Square and audio stages."""
from pathlib import Path
import os
import shutil
import subprocess
import sys

HOST = Path(__file__).resolve().parent / "host"
UNITS = ("square", "physics", "music", "effects", "cues", "voices")


def run(pc, work, output):
    if not os.environ.get("PORT_ROOT"):
        raise ValueError("set PORT_ROOT to the shared port source with build-release/")
    src = Path(os.environ["PORT_ROOT"]).resolve(strict=True)
    release = src / "build-release"
    libraries = sorted(release.glob("libnfsu_*.a"))
    if not libraries or not (src / "include/nfsu").is_dir():
        raise ValueError("missing host headers or PORT_ROOT/build-release/libnfsu_*.a")
    cc = shutil.which("g++")
    if cc is None:
        raise ValueError("put the host g++ and runtime DLLs on PATH")
    stage = work / "pack"
    private = stage / "romfs"
    private.mkdir(parents=True)
    env = dict(os.environ, TMP=str(stage), TEMP=str(stage), TMPDIR=str(stage),
               OPENBLAS_NUM_THREADS="1")
    rom = work / "romfs"
    square = output / "3ds/SquareData/v2"
    square.mkdir(parents=True, exist_ok=True)
    flags = ["-std=c++20", "-O2", "-ffp-contract=off"]
    flags += ["-I" + str(p) for p in (src / "include", src / "src", release / "generated")]
    link = ["-Wl,--start-group", *libraries, "-Wl,--end-group"]
    if os.name == "nt":
        link += ["-lwinmm", "-lws2_32", "-lole32", "-luuid"]

    def execute(command, log):
        result = subprocess.run(command, cwd=stage, env=env, stdout=log, stderr=subprocess.STDOUT)
        if result.returncode:
            raise RuntimeError(f"{Path(command[0]).name} exited {result.returncode}, see {log.name}")

    for name in UNITS:
        exe = stage / (name + ".exe")
        print(f"Exporting {name}", flush=True)
        with (stage / (name + ".log")).open("xb") as log:
            execute([cc, *flags, HOST / (name + ".cpp"), *link, "-o", exe], log)
            execute([exe, pc], log)
            if name == "square":
                execute([sys.executable, "-B", HOST / "square.py"], log)

    for path in sorted(private.iterdir()):
        dest = square if path.name in {"square.bin", "contact.bin", "world.bin", "trax.bin"} else rom
        target = dest / path.name
        if not path.is_file() or target.exists():
            raise ValueError(f"unexpected exporter output or existing file {target}")
        # Output and work may be on different volumes.
        shutil.move(path, target)
