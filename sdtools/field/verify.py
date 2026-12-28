"""Check the field export against a local original RomFS, without shipping it."""

import argparse
from pathlib import Path
from struct import unpack_from


def files(root):
    names = ("actors33.bin", "cars.bin", "reduced.bin", "shell.bin", "contact.bin", "field.bin")
    paths = {Path(name) for name in names}
    for pattern in ("event*.dat", "pair*.dat", "Motion/*", "grids/**/*"):
        paths.update(p.relative_to(root) for p in root.glob(pattern) if p.is_file())
    return paths


def normalized(raw, kind):
    """Clear only padding in the original structures. Never mask output bytes."""
    data = bytearray(raw)

    def word(pos):
        return unpack_from("<I", data, pos)[0]

    def clear(pos, n):
        if pos + n > len(data):
            raise ValueError("Invalid padding span")
        data[pos : pos + n] = bytes(n)

    def vehicle(pos):
        # Bytes after traction_limit, aero.enabled, nitrous.installed,
        # drift_mode and damage_layout.sectors in the 824-byte ABI.
        for offset in (513, 521, 533, 549):
            clear(pos + offset, 3)
        clear(pos + 643, 1)
        return pos + 824

    def hull(pos):
        pos += 4 + word(pos) * 12
        count = word(pos)
        pos += 4
        for _ in range(count):
            pos += 4 + word(pos) * 4
        return pos

    if kind == "contact.bin":
        if raw[:4] != b"PHQ3" or word(4) != 824:
            raise ValueError("Unexpected contact ABI")
        pos = vehicle(76)
        if pos != len(raw):
            polys, cells, indices, nodes, faces = unpack_from("<5I", raw, 56)
            pos += 40 + polys * 52 + cells * 16 + nodes * 24 + indices * 4 + faces * 80
            pos += 4 + word(pos) * 48
            count = word(pos)
            for i in range(count):
                clear(pos + 4 + i * 32 + 28, 4)  # tail of TrackPathNode
    elif kind.startswith("field") and kind.endswith(".bin"):
        if raw[:4] != b"DED1" or word(4) != 168:
            raise ValueError("Unexpected opening field ABI")
        pos = hull(12) + 168 + 12 + 44
        for _ in range(3):
            pos = vehicle(pos)
            clear(pos + 41, 7)  # tail of VehiclePose
            pos = hull(pos + 48)
            for _ in range(2):
                pos += 4 + word(pos)
            pos += 10
        for _ in range(word(8)):
            pos = hull(vehicle(pos))
            pos += 4 + word(pos) + 4
        if pos != len(data):
            raise ValueError("Unexpected field size")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("generated", type=Path)
    args = parser.parse_args()
    expected = files(args.reference)
    actual = files(args.generated)
    if expected != actual or len(expected) != 421:
        raise ValueError(f"Wrong file set ({len(actual)}), paths differ: {expected ^ actual}")
    mismatches, exact, padded = 0, 0, 0
    for path in sorted(expected):
        raw = (args.reference / path).read_bytes()
        result = (args.generated / path).read_bytes()
        cleaned = normalized(raw, path.name)
        if result != cleaned:
            first = next((i for i, (a, b) in enumerate(zip(result, cleaned)) if a != b), None)
            print(f"{path} expected {len(raw)}, got {len(result)}, first difference {first}")
            mismatches += 1
        elif result == raw:
            exact += 1
        else:
            padded += 1
    print(f"Identical {exact}, zeroed padding only {padded}, mismatches {mismatches}")
    return int(bool(mismatches))


if __name__ == "__main__":
    raise SystemExit(main())
