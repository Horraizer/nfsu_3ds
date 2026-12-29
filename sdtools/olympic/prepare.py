"""Generate Olympic Square visibility, road, lighting and start scene data.

Run from the repository root with Python 3.12, NumPy, SciPy and a C++20
MinGW toolchain. PORT_ROOT points to the host source and its build-release.
Everything in this subset is staged in --work/romfs. The shared driver's
--output and --addons arguments do not contribute to these files.
"""

import argparse
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import editions


# Exact Release 50 RomFS layout. Visibility indices refer to the v2 mesh.
EXPECTED = {
    "detail.bin": "0b180c7a84d144b451c8a1dbbcfd18dd18c442f428e99d8cb65ce4604468aacd",
    "floors.bin": "eaf8c27e4362b85afd584887ffa4580ef673fa5aac7c93b35a082f20e727294e",
    "leaf.bin": "7dc440525f959462060343c8551637101d0fe75506f1cd6c3b7e3aa030fa7106",
    "lights.bin": "3ea59d9f2f26de8da76ee8ac7b761e0e9b696fc9dd9e55a3e9af70cc2bfd6047",
    "opening.bin": "d1467bd5c08c2ac97c9d420f52493224b8448bfd9e1f39d019b34ab2b20d748b",
    "paving.bin": "e36c33f166db10c42ffeb4283363fb5d83cd15d4d76842ec2d77f793ff65d99c",
    "roadlights.bin": "504dc1e6734bdc85a02c749eea5dca11f161d06dbdc22344e7024b3079ba07f4",
    "sight.bin": "080f016e8c464a535ed017396d759521779f13158eea14462a76787c01b9a8d3",
    "turn.bin": "3da3484de4d50b9082e824716bfb6b4b36e2d8a7c56b54e801bc1d9b044042b6",
    "view.bin": "29e9c72c103d3c3711b45a6ec8a6b62b47f5706d93e4437907c24f3d7151edc6",
    "wide.bin": "589910c4b3f096e7b56cf6b5cb7bdb5c6eb430f5b377d7eb33385147ec206515",
}


# SHA-256 over the eleven binary digests in filename order. Both the
# visibility lists and the annotated materials depend on host draw order.
CONSOLE_SETS = {
    "ps": "0e46ce83c48a0550e7bfd242387a7c9ae37523e9755f6ec0d2b4c911d0f7613b",
    "gc": "9ff5f6118a2a45cf1b5475295fb76a6c5c7c0de2a5bbda3f89880fefae31f338",
    "xb": "d8c8748b29c582899d49f05b863b26d712e8ffb6383750ed5c935a4167948422",
}


def digest(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def verify(results, edition):
    group = hashlib.sha256()
    for name, sha in sorted(EXPECTED.items()):
        actual = digest(results / name)
        if not (results / name).stat().st_size:
            raise ValueError(f"Empty Olympic file {name}")
        if not edition and actual != sha:
            raise ValueError(
                f"{name} SHA-256 {actual} differs from the Olympic Square reference {sha}"
            )
        group.update(bytes.fromhex(actual))
    if edition and group.hexdigest() != CONSOLE_SETS[edition]:
        raise ValueError(
            f"Unexpected Olympic Square output for {edition} ({group.hexdigest()}). "
            "Check the source edition and rebuild the matching host libraries."
        )


def check_pc(pc):
    for name, sha in (
        ("FrontEnd/FrontB.lzc", "76f368d5e5e30f96a8182bf457dba4491395e075c3f336d86a32012b56e16f90"),
        ("Global/GLOBALB.BUN", "39df38fac2be7ca0f0d0a92e0113caaeda5b1c60e14436c612b3d0874afc8db9"),
    ):
        if digest(pc / name) != sha:
            raise ValueError(f"Expected the original Underground 1.4 USA file {name}")


def compile_tool(name, port, directory, env):
    build = port / "build-release"
    executable = directory / (name + (".exe" if os.name == "nt" else ""))
    command = [
        env.get("CXX", "g++"),
        "-std=c++20",
        "-O3",
        "-ffp-contract=off",
        HERE / (name + ".cpp"),
        "-o",
        executable,
    ]
    if name in ("extract", "opening"):
        libraries = sorted(build.glob("libnfsu_*.a"))
        if not libraries or not (build / "generated/nfsu").is_dir():
            raise ValueError(f"Build the Release host libraries and generated headers in {build}")
        command.extend(
            [
                "-I",
                port / "include",
                "-I",
                port / "src",
                "-I",
                build / "generated",
                "-L",
                build,
                "-Wl,--start-group",
            ]
        )
        command.extend("-l:" + library.name for library in libraries)
        command.append("-Wl,--end-group")
        if os.name == "nt":
            command.extend(["-lws2_32", "-lwinmm", "-lbcrypt", "-lole32", "-luser32", "-lgdi32"])
    print(f"Olympic Square - compiling {name}", flush=True)
    subprocess.run(command, cwd=directory, env=env, check=True)
    return executable


def generate(pc, directory, port, edition=None):
    (directory / "romfs").mkdir()
    env = dict(
        os.environ,
        OPENBLAS_NUM_THREADS="1",
        TMP=str(directory),
        TEMP=str(directory),
        TMPDIR=str(directory),
    )

    def tool(name):
        return compile_tool(name, port, directory, env)

    def run(*args):
        subprocess.run(args, cwd=directory, env=env, check=True)

    run(tool("extract"), pc)
    for script in ("square.py", "paving.py", "detail.py"):
        args = [edition] if edition and script != "square.py" else []
        run(sys.executable, "-B", HERE / script, *args)
    sight = tool("sight")
    run(sight)
    run(sight, "wide")
    for name in ("view", "sweep", "floorviews", "bake_mips"):
        run(tool(name))
    run(tool("opening"), pc)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("pc", "addons", "output", "work"):
        parser.add_argument("--" + arg, type=Path, required=arg != "addons")
    parser.add_argument("--edition", choices=editions.ID)
    args = parser.parse_args()
    pc, work = args.pc.resolve(), args.work.resolve()
    destination = work / "romfs"
    inputs = (pc,) if args.addons is None else (pc, args.addons.resolve())
    for source in inputs:
        if work.is_relative_to(source) or destination.resolve().is_relative_to(source):
            parser.error("Use a work directory outside the read-only game and add-on directories.")
    if destination.resolve() != destination:
        parser.error("Expected an ordinary romfs staging directory.")
    port = Path(os.environ.get("PORT_ROOT", HERE.parents[1] / "host")).resolve()
    if args.edition:
        files = editions.normalized(args.edition)
        for name in ("FrontEnd/FrontB.lzc", "Global/GLOBALB.BUN"):
            if digest(pc / name) != files[name][1]:
                raise ValueError(f"Unexpected {args.edition} bank {name}")
    else:
        check_pc(pc)
    work.mkdir(parents=True, exist_ok=True)
    # Fresh intermediates on every run. A failed converter cannot reuse a
    # previous pack or expose partial visibility data to other stages.
    with tempfile.TemporaryDirectory(prefix="olympic-", dir=work) as folder:
        directory = Path(folder)
        generate(pc, directory, port, args.edition)
        results = directory / "romfs"
        verify(results, args.edition)
        destination.mkdir(exist_ok=True)
        for name in EXPECTED:
            (results / name).replace(destination / name)
        print(f"Olympic Square - verified and staged {len(EXPECTED)} files", flush=True)


if __name__ == "__main__":
    main()
