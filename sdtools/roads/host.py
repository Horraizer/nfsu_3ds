"""Build the offline converters against the supplied host port."""

import os
import subprocess
import sys
from pathlib import Path

SOURCE = Path(__file__).resolve().parent


def compile_host(folder, name):
    root = Path(os.environ["PORT_ROOT"]).resolve()
    build = root / "build-release"
    compiler = os.environ.get("CXX", "g++")
    args = [compiler, "-std=c++20", "-ffp-contract=off", SOURCE / (name + ".cpp")]
    suffix = ".exe" if sys.platform == "win32" else ""
    if name == "gear":
        suffix = ".dll" if sys.platform == "win32" else ".so"
        args.extend(["-shared", "-fPIC", "-O3"])
    elif name in {"keep", "square30", "sky"}:
        args.extend(["-O3", "-fopenmp"])
    else:
        libraries = sorted(build.glob("libnfsu_*.a"))
        if not libraries:
            raise RuntimeError(f"No host libraries in {build}")
        for directory in (root / "include", root / "src", build / "generated"):
            args.extend(["-I", directory])
        args.extend(["-O2", "-Wl,--start-group", *libraries, "-Wl,--end-group"])
        if sys.platform == "win32":
            args.extend(["-lwinmm", "-lws2_32", "-lole32", "-luuid"])
    folder.mkdir(exist_ok=True, parents=True)
    path = folder / (name + suffix)
    subprocess.run([*args, "-o", path], check=True)
    return path
