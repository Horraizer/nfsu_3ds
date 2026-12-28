import collections
import struct

import numpy as np


def tiled(h, w):
    y, x = np.indices((h, w), dtype=np.int32)
    return (
        ((y // 8) * (w // 8) + x // 8) * 64
        + (x & 1)
        + ((y & 1) << 1)
        + ((x & 2) << 1)
        + ((y & 2) << 2)
        + ((x & 4) << 2)
        + ((y & 4) << 3)
    )


def chain(raw, w, h, cut):
    a = np.frombuffer(raw, dtype="<u2")[tiled(h, w)]
    out = []
    alpha = (a & 1).astype(np.float32)
    rgb = ((a[:, :, None] >> np.array([11, 6, 1])) & 31).astype(np.float32)
    assert cut or alpha.min() == 1
    levels = np.dstack([rgb * alpha[:, :, None], alpha])
    while min(w, h) >= 16:
        w //= 2
        h //= 2
        levels = levels.reshape(h, 2, w, 2, 4).mean(axis=(1, 3))
        v = levels[:, :, 3]
        c = levels[:, :, :3] / np.maximum(v[:, :, None], 1.0e-6)
        if cut:
            # Straight alpha color. Correct cutout coverage for PICA alpha > 90.
            quant = np.rint(c * (15 / 31)).astype(np.uint16)
            ca = np.rint(v * 15).astype(np.uint16)
            q = (quant[:, :, 0] << 12) | (quant[:, :, 1] << 8) | (quant[:, :, 2] << 4) | ca
        else:
            quant = np.rint(c).astype(np.uint16)
            q = (quant[:, :, 0] << 11) | (quant[:, :, 1] << 6) | (quant[:, :, 2] << 1) | 1
        tile = np.empty(w * h, dtype="<u2")
        tile[tiled(h, w)] = q
        out.append(tile.tobytes())
    return b"".join(out)


def build(key, base, square, pavement):
    b = square.read_bytes()
    magic, path, snaps, n, car, calls, verts, inds = struct.unpack_from("<8I", b)
    assert magic == 0x324C5351
    start = 32 + path * 16 + snaps * 12
    pos = start + n * 32 + 4 * (car + calls) + 16 * verts + 2 * inds
    (count,) = struct.unpack_from("<I", b, pos)
    pos += 4
    assert 0 < count <= 1200
    shift = 10 if count <= 1024 else 11
    used = collections.Counter()
    modes = collections.defaultdict(set)
    for i in range(n):
        _, size, t = struct.unpack_from("<3I", b, start + i * 32)
        k = t & ((1 << shift) - 1)
        used[k] += size
        modes[k].add(t >> shift)
    images = {}
    for i in range(count):
        w, h, f = struct.unpack_from("<3I", b, pos)
        pos += 12
        images[i] = (w, h, f, b[pos : pos + w * h * 2])
        pos += w * h * 2
    assert pos + 4 == len(b)
    paving = pavement.read_bytes()
    tag, segments, replacements = struct.unpack_from("<3I", paving)
    assert tag == 0x31564150
    paved = set()
    for i in range(segments):
        (j,) = struct.unpack_from("<I", paving, 12 + i * 4)
        (tile,) = struct.unpack_from("<I", b, start + j * 32 + 8)
        paved.add(tile)
    off = 12 + 4 * segments
    for _ in range(replacements):
        i, w, h, f = struct.unpack_from("<4I", paving, off)
        off += 16
        images[i] = w, h, f, paving[off : off + w * h * 2]
        off += w * h * 2
    todo = []
    for i, (w, h, f, raw) in images.items():
        if f or not used[i] or max(modes[i]) > 1 or min(w, h) < 16 or max(w, h) > 256:
            continue
        assert not (w & (w - 1) or h & (h - 1))
        cut = np.any((np.frombuffer(raw, dtype="<u2") & 1) == 0)
        if cut and modes[i] != {1}:
            continue
        kind = 1 if cut else (2 if i in paved else 0)
        priority = (1 if kind == 2 else 0, used[i] * (2 if cut else 1) / (w * h) ** 0.5)
        todo.append((priority, i, kind))
    table = []
    payload = []
    space = 0
    for score, i, k in sorted(todo, reverse=True):
        w, h, _, raw = images[i]
        if space + (w * h // 2) > 448 * 1024:
            continue
        levels = chain(raw, w, h, k == 1)
        if space + len(levels) > 448 * 1024:
            continue
        table.append(struct.pack("<5I", i, w, h, len(levels), k))
        payload.append(levels)
        space += len(levels)
    assert space
    out = base / f"detail40/{key}.bin"
    out.write_bytes(
        struct.pack("<4I", 0x3044504D, count, len(table), space)
        + b"".join(table)
        + b"".join(payload)
    )
    print(key, count, len(table), space)
