import struct

import numpy as np


def decode(w, h, fmt, b):
    if fmt == 0:
        return np.frombuffer(b, "u1").reshape(h, w, 4)
    q = np.frombuffer(b, "u1").reshape(-1, 8 * fmt)
    t = q[:, -8:].copy()
    pix = t[:, :4].copy().view("<u2")
    rgba = np.stack(
        [
            ((pix >> 11) * 255 + 15) // 31,
            (((pix >> 5) & 63) * 255 + 31) // 63,
            ((pix & 31) * 255 + 15) // 31,
            0 * pix + 255,
        ],
        axis=2,
    ).astype("u2")
    pal = np.concatenate(
        [
            rgba,
            (2 * rgba[:, 0:1] + rgba[:, 1:2] + 1) // 3,
            (rgba[:, 0:1] + 2 * rgba[:, 1:2] + 1) // 3,
        ],
        axis=1,
    )
    if fmt == 1:
        mask = pix[:, 0] <= pix[:, 1]
        pal[mask, 2] = (rgba[mask, 0] + rgba[mask, 1]) // 2
        pal[mask, 3] = 0
    idx = (t[:, 4:].copy().view("<u4") >> (2 * np.arange(16))) & 3
    c = pal[np.arange(len(t))[:, None], idx].astype("u1")
    if fmt == 2:
        c[:, :, 3] = (((q[:, :8, None] >> np.array([0, 4])) & 15) * 17).reshape(-1, 16)
    return c.reshape(h // 4, w // 4, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(h, w, 4)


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
