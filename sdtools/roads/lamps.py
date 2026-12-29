"""Link the edition's own lamp materials to the generated race grids."""
import hashlib
import json
from pathlib import Path
import re
import struct


def templates():
    text = (Path(__file__).resolve().parents[2] / "lamp39.inc").read_text("ascii")
    links = [tuple(map(int, line.split(","))) for line in re.findall(r"^\{([\d,]+)\},", text, re.M)]
    routes = re.findall(r'^\{"([^"]+)",\d+,(\d+),(\d+)\},', text, re.M)
    if len(links) != 2528 or len(routes) != 571:
        raise ValueError("Incomplete lamp routing table")
    return links, routes


def route(data, links, references):
    magic, size = struct.unpack_from("<2I", data)
    if magic != 0x3144464e or not 0 < size <= 512:
        raise ValueError("Invalid grid paint table")
    images = {}
    pos = 8
    for i in range(size):
        w, h, fmt = struct.unpack_from("<3I", data, pos)
        end = pos + 12 + w * h * 2
        if not w or not h or fmt > 1 or end > len(data):
            raise ValueError("Invalid grid paint image")
        if w <= 128 and h <= 128:
            images[hashlib.sha256(data[pos:end]).hexdigest()] = i
        pos = end

    draws = set()
    for actor in range(1 + max(row[4] for row in links)):
        vertices, indices, count = struct.unpack_from("<3I", data, pos)
        pos += 60
        for _ in range(count):
            _, _, tex, bank = struct.unpack_from("<4I", data, pos)
            draws.add((actor, tex % 1024, bank // 16 % 16))
            pos += 16
        pos += 20 * vertices + 2 * indices
        if pos > len(data):
            raise ValueError("Truncated grid mesh")

    rows = bytearray()
    for original, _, _, _, actor, coat, _, _, _ in links:
        ref = references[str(original)]
        matches = []
        for candidate in (ref, ref.get("alternate")):
            if candidate:
                index = images.get(candidate["hashes"][str(coat)])
                if (actor, index, coat) in draws:
                    matches.append((candidate, index))
        if len(matches) != 1:
            raise ValueError(
                f"Expected one lamp material {original} for actor {actor} coat {coat}, "
                f"found {len(matches)}"
            )
        ref, index = matches[0]
        rows.extend(struct.pack("<I3H2B", ref["offset"], index, ref["w"], ref["h"],
                                ref["count"], ref["rgba"]))
    return rows, size


def finish(work):
    references = json.loads((work / "lamp39.json").read_text("ascii"))
    links, routes = templates()
    directory = bytearray()
    sizes = bytearray()
    for name, start, count in routes:
        folder, relative = name.split(":/")
        path = work / {"romfs": "romfs", "ug28": "worlds"}[folder] / relative / "cars.bin"
        if int(start) * 12 != len(directory):
            raise ValueError(f"Unexpected lamp route ordering for {name}")
        try:
            rows, size = route(path.read_bytes(), links[int(start):int(start)+int(count)], references)
        except (ValueError, struct.error) as exc:
            raise ValueError(f"{path}: {exc}") from exc
        directory.extend(rows)
        sizes.extend(struct.pack("<H", size))
    if len(directory) != len(links) * 12:
        raise ValueError("Incomplete lamp data")
    with (work / "romfs/lamp39.bin").open("ab") as stream:
        stream.write(directory)
        stream.write(sizes)
        stream.write(struct.pack("<II4s", len(links), len(routes), b"LM54"))
