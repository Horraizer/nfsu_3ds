"""Bake selected Olympic Square minification levels from the supplied SD and road data."""

import collections
import struct
import sys
from pathlib import Path

import numpy as np


def ints(f, n):
    return struct.unpack(f"<{n}I", f.read(4 * n))


def unpack(v, w, h, fmt):
    y, x = np.indices((h, w))

    def spread(x):
        return (x & 1) + 2 * (x & 2) + 4 * (x & 4)

    i = ((y // 8) * (w // 8) + x // 8) * 64 + spread(x) + 2 * spread(y)
    q = v[i]
    if fmt:
        return np.stack([((q >> j) & 15) * 17 for j in [12, 8, 4, 0]], axis=2).astype("u1")
    return np.stack([((q >> j) & 31) * 255 // 31 for j in [11, 6, 1]] + [(q & 1) * 255], axis=2).astype(
        "u1"
    )


world = Path("square.bin")
with world.open("rb") as f:
    tag, path, ns, nb, nc, nd, nv, ni = ints(f, 8)
    f.seek(path * 16 + ns * 12, 1)
    batches = np.fromfile(f, "4u4,4f", nb)
    modes = collections.defaultdict(set)
    for (start, count, v, bank), bounds in batches:
        modes[v % 1024].add(int(v // 1024))
    f.seek((nc + nd) * 4 + nv * 16 + ni * 2, 1)
    (n,) = ints(f, 1)
    orig = {}
    for k in range(n):
        w, h, a = ints(f, 3)
        raw = np.fromfile(f, "<u2", w * h)
        orig[k] = w, h, a, unpack(raw, w, h, a)
with open("romfs/paving.bin", "rb") as f:
    tag, nb, nr = ints(f, 3)
    f.seek(nb * 4, 1)
    pave = {}
    for _ in range(nr):
        k, w, h, m = ints(f, 4)
        pave[k] = w, h, unpack(np.fromfile(f, "<u2", w * h), w, h, m)

# Material slots are indexed by the v2 square pack. Never auto-filter unrelated signs.
walls = {
    1,
    5,
    6,
    9,
    10,
    12,
    15,
    16,
    17,
    22,
    23,
    26,
    28,
    29,
    31,
    33,
    36,
    38,
    39,
    40,
    41,
    42,
    43,
    45,
    46,
    48,
    50,
    53,
    54,
    55,
    64,
    69,
    71,
    72,
    73,
    77,
    84,
    88,
    89,
    90,
    101,
    102,
    103,
    108,
    109,
    120,
    123,
    124,
    125,
    127,
    131,
    135,
    185,
    193,
    194,
    196,
    197,
    201,
    210,
    213,
    214,
    238,
    247,
    251,
    253,
    258,
    259,
    260,
    265,
    267,
    268,
    288,
    289,
    291,
    295,
    296,
    303,
    308,
    310,
    311,
    312,
    313,
    314,
    329,
    336,
    354,
    358,
    360,
    361,
    365,
    369,
    371,
    372,
    379,
    380,
    385,
    386,
    388,
    389,
    394,
    398,
    399,
    421,
    431,
    432,
    435,
    438,
    446,
    448,
    453,
    458,
    461,
    464,
    481,
    483,
    484,
    494,
    517,
    527,
    540,
    545,
    546,
    555,
    557,
    569,
    571,
    582,
    591,
    595,
    599,
    615,
    618,
    624,
    631,
    632,
    636,
    637,
    639,
    645,
    649,
    653,
    654,
    661,
}
windows = {
    2,
    11,
    13,
    56,
    57,
    58,
    59,
    60,
    62,
    76,
    79,
    114,
    115,
    184,
    186,
    191,
    192,
    209,
    234,
    236,
    237,
    246,
    262,
    263,
    264,
    279,
    280,
    336,
    353,
    355,
    356,
    357,
    363,
    387,
    397,
    408,
    411,
    433,
    489,
    492,
    541,
}
lit = {147, 159, 160, 276, 278, 343, 401, 531, 583, 596, 614, 638, 651}
plainroad = {91, 92, 94, 307}
if __name__ == "__main__" and len(sys.argv) == 2:
    import materials

    slots = materials.indices(sys.argv[1])
    walls, windows, lit, plainroad = (
        {slots[key] for key in group} for group in (walls, windows, lit, plainroad)
    )
assert len(orig) == 664 and all(k in pave for k in plainroad)


def pack(rgb, alpha, fmt):
    h, w = alpha.shape
    y, x = np.indices((h, w))
    spread = lambda v: (v & 1) + 2 * (v & 2) + 4 * (v & 4)
    idx = ((y // 8) * (w // 8) + x // 8) * 64 + spread(x) + 2 * spread(y)
    scale = 15 if fmt else 31
    r, g, b = np.rint(np.clip(rgb, 0, 255) * scale / 255).astype("u2").transpose(2, 0, 1)
    if fmt:
        data = (r << 12) | (g << 8) | (b << 4) | np.rint(alpha * 15).astype("u2")
    else:
        # Preserve the spatial average of the wet mask even in a small mip.
        threshold = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) + 0.5) / 16
        data = (r << 11) | (g << 6) | (b << 1) | (alpha > threshold[y % 4, x % 4])
    dst = np.empty(w * h, dtype="<u2")
    dst[idx] = data
    return dst.tobytes()


def avg(a):
    h, w = a.shape[:2]
    return a.reshape((h // 2, 2, w // 2, 2) + a.shape[2:]).mean((1, 3))


def build():
    table = []
    blobs = []
    counts = collections.Counter()
    for k in sorted(walls | windows | lit | plainroad):
        w, h, fmt, p = orig[k]
        if k in plainroad:
            w, h, p = pave[k]
            fmt = 0
            assert p[:, :, 0].max() < 160
        else:
            assert k not in pave
        if min(w, h) < 16:
            continue
        assert modes[k] == ({3} if k in lit else {0}), (k, modes[k])
        kind = 3 if k in plainroad else 2 if k in lit else 1 if k in windows else 0
        assert fmt == int(kind == 2)
        rgb = p[:, :, :3].astype("f")
        alpha = p[:, :, 3].astype("f") / 255
        data = b""
        level = 0
        while min(alpha.shape) >= 16:
            level += 1
            if kind == 2:
                rgb = avg(rgb * alpha[:, :, None])
                alpha = avg(alpha)
                rgb /= np.maximum(alpha[:, :, None], 0.0001)
            else:
                rgb = avg(rgb)
                alpha = avg(alpha)
            shade = rgb
            if kind in (1, 2):
                # Group tiny lit panes horizontally while retaining bands between floors.
                blur = (np.roll(rgb, 1, 1) + np.roll(rgb, -1, 1)) * 0.5
                f = min(0.34, 0.14 * level)
                shade = (rgb * (1 - f) + blur * f) * (1 - min(0.17, 0.063 * level))
                if kind == 2:
                    shade = rgb * (1 - min(0.14, 0.05 * level))
            data += pack(shade, alpha, fmt)
        table.append(struct.pack("<5I", k, w, h, len(data), kind))
        counts[kind] += 1
        blobs.append(data)
    total = sum(map(len, blobs))
    assert total <= 672 * 1024
    Path("romfs/detail.bin").write_bytes(
        struct.pack("<4I", 0x354C5444, len(orig), len(table), total) + b"".join(table + blobs)
    )
    print("walls, windows, lamps, road", sorted(counts.items()), "levels bytes", total)


if __name__ == "__main__":
    build()
