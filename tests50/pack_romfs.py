"""Exercise the standalone CLI with a complete prepared RomFS and the real SDK."""
from itertools import combinations
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import romfs


def check(prepared, work):
    builder = Path(__file__).resolve().parents[1] / "build_source.py"
    root = work / "romfs"
    output = work / "sd"
    target = output / "3ds/UGData/career50.romfs"
    target.parent.mkdir(parents=True)
    previous = b"previous archive"
    target.write_bytes(previous)
    shutil.copytree(prepared, root, copy_function=shutil.copyfile)
    command = [sys.executable, "-B", builder, "--pack-romfs", root, "--output", output]

    def reject(reason):
        result = subprocess.run(command, capture_output=True, text=True)
        report = result.stdout + result.stderr
        if target.read_bytes() != previous:
            raise RuntimeError("replaced previous archive for " + reason)
        if result.returncode == 0 or reason not in report:
            raise RuntimeError("expected " + reason + ", got " + report)
        if list(target.parent.iterdir()) != [target]:
            raise RuntimeError("packing left temporary output")
        print("PASS unchanged existing archive after", reason, flush=True)

    field = root / "field.bin"
    original = field.read_bytes()
    field.unlink()
    reject("Missing RomFS member field.bin")
    field.write_bytes(original[:-1])
    reject("Wrong RomFS size for field.bin")
    field.write_bytes(bytes([original[0] ^ 1]) + original[1:])
    reject("RomFS SHA-256 mismatch for field.bin")
    field.write_bytes(original)
    extra = root / "extra.bin"
    extra.write_bytes(b"unexpected")
    reject("Unexpected RomFS member extra.bin")
    extra.unlink()

    bonus = ("Addons/M3GTR.audio.bin", "hud-M3GTR.bin", "shop/M3GTR/cars.bin")
    present = [name for name in bonus if (root / name).is_file()]
    if present and len(present) != len(bonus):
        raise RuntimeError("The supplied test tree has an incomplete BMW group")
    if present:
        audio = root / bonus[0]
        with audio.open("r+b") as stream:
            first = stream.read(1)[0]
            stream.seek(0)
            stream.write(bytes([first ^ 1]))
        reject("RomFS SHA-256 mismatch for " + bonus[0])
        shutil.copyfile(prepared / bonus[0], audio)
        for count in (1, 2):
            for removed in combinations(bonus, count):
                print("Omitting", ", ".join(removed), flush=True)
                for name in removed:
                    (root / name).unlink()
                reject("Missing RomFS member " + min(removed))
                for name in removed:
                    shutil.copyfile(prepared / name, root / name)
        for name in bonus:
            (root / name).unlink()
        wrong_type = root / "shop/M3GTR/cars.bin"
        wrong_type.mkdir()
        reject("Unexpected RomFS member shop/M3GTR/cars.bin")
        wrong_type.rmdir()

        field.unlink()
        reject("Missing RomFS member field.bin")
        field.write_bytes(original)
    subprocess.run(command, check=True)
    romfs.verify(root, target)
    if present:
        for name in bonus:
            shutil.copyfile(prepared / name, root / name)
        subprocess.run(command, check=True)
        romfs.verify(prepared, target)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: python -B tests50/pack_romfs.py PREPARED_ROMFS SCRATCH_DIRECTORY")
    source, scratch = (Path(arg).resolve(strict=True) for arg in sys.argv[1:])
    if source == scratch or source in scratch.parents:
        raise SystemExit("Scratch must be outside the prepared tree")
    with tempfile.TemporaryDirectory(dir=scratch, prefix="romfs-test-") as folder:
        check(source, Path(folder))
