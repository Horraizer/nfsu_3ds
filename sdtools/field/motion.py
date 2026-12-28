"""Convert local world-object vertices and textures to the handheld layout."""

import struct

import numpy as np
from tiles import tile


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
        [rgba, (2 * rgba[:, 0:1] + rgba[:, 1:2] + 1) // 3, (rgba[:, 0:1] + 2 * rgba[:, 1:2] + 1) // 3],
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


def pack(folder, destination):
    with (folder / "motion.raw").open("rb") as f:

        def count():
            return struct.unpack("<I", f.read(4))[0]

        batches = np.fromfile(f, dtype="<u4,<u4,<u4,<u4", count=count())
        vertices = np.fromfile(f, dtype="3f,2f,4u1", count=count())
        textures = []
        for _ in range(count()):
            size = count()
            w, h, fmt = struct.unpack("<III", f.read(12))
            textures.append((w, h, fmt, f.read(size - 12)))
        if f.read():
            raise ValueError("Trailing motion data")
    modes = {"opaque": 0, "alpha_tested": 1, "source_over": 2, "additive": 3}
    materials = (folder / "materials.txt").read_text("ascii").splitlines()
    if len(materials) != len(batches):
        raise ValueError("Material count mismatch")
    blended = {b[2] for m, b in zip(materials, batches) if modes[m] >= 2}
    with destination.open("wb") as f:
        f.write(struct.pack("<III", len(textures), len(batches), len(vertices)))
        for i, texture in enumerate(textures):
            f.write(tile(decode(*texture), 128, i in blended))
        for material, batch in zip(materials, batches):
            start, size, texture, mesh = batch
            points = vertices["f0"][start : start + size]
            radius = np.linalg.norm(points, axis=1).max()
            f.write(struct.pack("<5If", start, size, texture, mesh, modes[material], radius))
        packed = np.zeros(len(vertices), dtype="4i2,2i2,4u1")
        if len(vertices) and np.abs(vertices["f0"]).max() >= 500:
            raise ValueError("Motion position out of range")
        packed["f0"][:, :3] = np.rint(vertices["f0"] * 64)
        packed["f0"][:, 3] = 1
        uv = vertices["f1"].reshape(-1, 3, 2)
        uv -= np.floor(uv.mean(1, keepdims=True))
        packed["f1"] = np.rint(uv.reshape(-1, 2) * 1024).clip(-32767, 32767)
        packed["f2"] = vertices["f2"]
        f.write(packed.tobytes())
