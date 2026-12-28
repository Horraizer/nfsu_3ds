"""Compare a mkromfs3ds archive to every file in its prepared source tree."""
import struct
import sys
from pathlib import Path


def verify(root, image):
    expected = {p.relative_to(root).as_posix(): p for p in root.rglob("*") if p.is_file()}
    total = len(expected)
    with image.open("rb") as archive:
        header = struct.unpack("<10I", archive.read(40))
        if header[0] != 40 or not total:
            raise ValueError("Empty input or invalid RomFS")
        directories, files, data = header[3], header[7], header[9]
        archive.seek(directories)
        folder = archive.read(header[4])
        archive.seek(files)
        table = archive.read(header[8])

        def path(offset):
            parents = []
            seen = set()
            while offset:
                if offset in seen:
                    raise ValueError("Directory loop")
                seen.add(offset)
                parent, _, _, _, _, size = struct.unpack_from("<6I", folder, offset)
                parents.append(folder[offset + 24:offset + 24 + size].decode("utf-16le"))
                offset = parent
            return list(reversed(parents))

        cursor = 0
        while cursor < len(table):
            parent, _, offset, size, _, n = struct.unpack_from("<2I2Q2I", table, cursor)
            name = table[cursor + 32:cursor + 32 + n].decode("utf-16le")
            full = "/".join(path(parent) + [name])
            src = expected.pop(full)
            if src.stat().st_size != size:
                raise ValueError("Incorrect size for " + full)
            archive.seek(data + offset)
            with src.open("rb") as original:
                for block in iter(lambda: original.read(1 << 20), b""):
                    if block != archive.read(len(block)):
                        raise ValueError("Incorrect bytes for " + full)
            cursor += 32 + ((n + 3) & ~3)
        if cursor != len(table) or expected:
            raise ValueError("Incomplete archive")
    print("PASS", total, "RomFS files, paths, sizes and bytes")


if __name__ == "__main__":
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
