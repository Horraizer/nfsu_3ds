"""Shared wheel deltas and the two LZ4 vinyl archives."""

import ctypes as ct
import hashlib
import os
import re
import struct
from contextlib import ExitStack
from ctypes.util import find_library
from functools import lru_cache

import numpy as np
from model import wheel


@lru_cache
def library():
    name = os.getenv("LZ4_LIBRARY") or find_library("lz4-1") or find_library("lz4")
    if not name:
        raise RuntimeError(
            "LZ4 library not found. Put lz4-1.dll on PATH or set LZ4_LIBRARY."
        )
    return ct.CDLL(name)


def compress(blob, level):
    lz = library()
    tmp = ct.create_string_buffer(lz.LZ4_compressBound(len(blob)))
    m = lz.LZ4_compress_HC(blob, tmp, len(blob), len(tmp), level)
    assert 0 < m <= len(tmp)
    restored = ct.create_string_buffer(len(blob))
    assert (
        lz.LZ4_decompress_safe(tmp, restored, m, len(blob)) == len(blob)
        and restored.raw == blob
    )
    return tmp.raw[:m]


def pack_wheels(path, keys):
    # Store one sequential file per car so the next stage needs only one mesh
    # at a time from each car. The keys are in the same order as hubs33.inc.
    with (path / "wheels.tmp").open("wb") as out:
        for key in keys:
            file = path / f"17_{key}.raw"
            data, nt = wheel(file)
            out.write(struct.pack("<III", key, len(data), nt))
            out.write(data)
            file.unlink()


def fetch(f, k):
    key, size, t = struct.unpack("<3I", f.read(12))
    assert key == k
    buf = f.read(size)
    a = 0
    for _ in range(t):
        x, y, _fmt = struct.unpack_from("<3I", buf, a)
        a += 12 + x * y * 2
    v, ix, n = struct.unpack_from("<3I", buf, a)
    assert a + 60 + n * 16 + v * 20 + ix * 2 == size
    r = a + 60 + n * 16
    header = buf[:a] + buf[a + 4 : r]
    vertices = np.frombuffer(buf, "<u2", count=v * 10, offset=r).reshape(v, 10)
    idx = np.frombuffer(buf, "<u2", count=ix, offset=r + 20 * v)
    return t, a, header, vertices, idx


def hubs(work, romfs, cars, keys):
    with ExitStack() as stack:
        files = {
            c: stack.enter_context((work / c / "wheels.tmp").open("rb"))
            for c in sorted(cars)
        }
        assert len(files) == 20
        pool = {}
        packed = bytearray()
        tables = {c: bytearray() for c in files}

        def save(b):
            if b not in pool:
                pool[b] = (len(packed), len(b))
                packed.extend(b)
            return pool[b]

        top = 0
        for j, k in enumerate(keys):
            rows = [fetch(f, k) for f in files.values()]
            nt, a, head, _v0, i0 = rows[0]
            for t, o, h, v, i in rows:
                assert (
                    t == nt and a == o and len(h) == len(head) and len(i) == len(i0)
                ), (k, t, o, len(h), len(i))
            match = np.stack([r[4] for r in rows], axis=1)
            _, first, inv = np.unique(
                match.view("V40").ravel(), return_index=True, return_inverse=True
            )
            inv = inv.ravel().astype("<u2")
            top = max(top, len(first))
            assert len(first) <= 3800, (k, len(first))
            base = None
            for c, (t, o, h, v, i) in zip(files, rows):
                vertices = v[i[first]]
                assert np.array_equal(vertices[inv], v[i])
                body = (
                    h[:a]
                    + struct.pack("<I", len(first))
                    + h[a:]
                    + vertices.tobytes()
                    + inv.tobytes()
                )
                if base is None:
                    base = body
                    src = save(compress(base, 5))
                # The first car defines a common ordered mesh. Store exact byte differences only.
                if body == base:
                    delta = (0, 0)
                else:
                    left = np.frombuffer(body, "<u2")
                    right = np.frombuffer(base, "<u2")
                    change = left - right
                    assert (right + change).tobytes() == body
                    delta = save(compress(change.tobytes(), 5))
                tables[c].extend(struct.pack("<7I", k, len(body), nt, *src, *delta))
            if j % 100 == 0:
                print("hubs", j, top, len(packed), flush=True)
        print("hubs complete", len(files), len(keys), top, len(packed), flush=True)
        for d, r in tables.items():
            path = romfs / "shop" / d / "wheels.bin"
            path.write_bytes(struct.pack("<4I", 0x354D4952, len(keys), top, 7200) + r)
        (romfs / "hubs35.bin").write_bytes(packed)


def console_films(work, outputs, index):
    # Keep the exact supported car/key selection and the runtime lookup order.
    # Recompute every offset and length from this edition. Repeated RLE blocks
    # share the same compressed span within each of the two archives.
    with ExitStack() as stack:
        streams = [stack.enter_context(path.open("xb")) for path in outputs]
        entries = [{}, {}]
        spans = [{}, {}]
        for car in sorted({car for car, key in index}):
            with (work / (car + ".bin")).open("rb") as src:
                while header := src.read(12):
                    key, count, remap = struct.unpack("<III", header)
                    token = car, key
                    style = index[token][0]
                    table = entries[style]
                    if token in table or not 0 < count <= 524288 or remap > 1:
                        raise ValueError(f"Bad vinyl {car}/{key}")
                    raw = src.read(4 * count)
                    if len(raw) != 4 * count:
                        raise ValueError(f"Truncated vinyl {car}/{key}")
                    digest = hashlib.sha256(raw).digest()
                    if digest not in spans[style]:
                        block = compress(raw, 8)
                        stream = streams[style]
                        spans[style][digest] = stream.tell(), len(block)
                        stream.write(block)
                    table[token] = struct.pack("<4I", *spans[style][digest], len(raw), remap)
        for style, out in enumerate(streams):
            for token, row in index.items():
                if row[0] == style:
                    out.write(entries[style][token])
            out.write(struct.pack("<I4s", len(entries[style]), b"LY54"))


def films(root, work, romfs, edition=None):
    # Use the runtime indices to reproduce both the ordering and deduplication.
    # A different compressed block length would invalidate offsets in the game.
    index = {}
    for file, style in [("films33.inc", False), ("films46.inc", True)]:
        for line in (root / file).read_text("ascii").splitlines():
            car, k, pos, m, n, remap = re.fullmatch(
                r'\{"(\w+)",(\d+)u,(\d+)u,(\d+)u,(\d+)u,([01])(?:,true)?\},', line
            ).groups()
            assert (car, int(k)) not in index
            index[car, int(k)] = (style, int(pos), int(m), int(n), int(remap))
    outputs = [romfs / "layers33.bin", romfs / "styles.bin"]
    if edition:
        console_films(work, outputs, index)
        return
    with ExitStack() as stack:
        streams = [stack.enter_context(path.open("w+b")) for path in outputs]
        written = [{}, {}]
        for car in sorted({car for car, k in index}):
            with (work / (car + ".bin")).open("rb") as src:
                while header := src.read(12):
                    key, count, flag = struct.unpack("<III", header)
                    style, pos, m, n, remap = index.pop((car, key))
                    assert 0 < count * 4 == n <= 2097152 and remap == flag
                    raw = src.read(n)
                    assert len(raw) == n
                    out = streams[style]
                    out.seek(pos)
                    seen = written[style]
                    if pos in seen:
                        assert seen[pos] == m
                        decoded = ct.create_string_buffer(n)
                        assert (
                            library().LZ4_decompress_safe(out.read(m), decoded, m, n)
                            == n
                            and decoded.raw == raw
                        )
                    else:
                        block = compress(raw, 8)
                        if len(block) != m:
                            raise RuntimeError(
                                f"vinyl {car}/{key}: compressed size mismatch, check LZ4 version"
                            )
                        out.write(block)
                        seen[pos] = m
        assert not index
        for table in written:
            end = 0
            for pos, m in sorted(table.items()):
                assert pos == end
                end += m
