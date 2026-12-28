import struct

import numpy as np


def tile(c, cap, blend):
    h, w = c.shape[:2]
    while max(h, w) > cap:
        a, b = (2 if h > 8 else 1), (2 if w > 8 else 1)
        c = c.reshape(h // a, a, w // b, b, 4).mean((1, 3)).astype("u1")
        h, w = c.shape[:2]
    if min(w, h) < 8:
        c = np.repeat(np.repeat(c, max(1, 8 // w), axis=1), max(1, 8 // h), axis=0)
        h, w = c.shape[:2]
    assert w >= 8 and h >= 8 and not (w & (w - 1) or h & (h - 1))
    r, g, b, a = c.astype("u2").transpose(2, 0, 1)
    color = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 78)
    if blend:
        color = ((r >> 4) << 12) | ((g >> 4) << 8) | ((b >> 4) << 4) | (a >> 4)

    def morton(v):
        return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2)

    y, x = np.indices((h, w))
    idx = ((y // 8) * (w // 8) + x // 8) * 64 + 2 * morton(y) + morton(x)
    out = np.empty(h * w, dtype="<u2")
    out[idx] = color
    return struct.pack("<III", w, h, int(blend)) + out.tobytes()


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
