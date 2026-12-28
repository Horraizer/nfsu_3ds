"""Exercise the standalone CLI with a complete prepared RomFS and the real SDK."""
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
