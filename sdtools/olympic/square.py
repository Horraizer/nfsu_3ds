"""Recreate the v2 mesh and texture layout privately for the visibility bakes."""

import struct
from pathlib import Path

import numpy as np


def load_drive():
    with open("drive.raw", "rb") as f:

        def count():
            return struct.unpack("<I", f.read(4))[0]

        def array(dtype):
            return np.fromfile(f, dtype=dtype, count=count())

        path = array("4f")
        snaps = array("f,u4,u4")
        calls = array("u4")
        batch = array("u4,u4,u4,u4,f,f,f,f")
        verts = array("3f,2f,4u1")
        tex = []
        for _ in range(count()):
            size = count()
            w, h, fmt = struct.unpack("<III", f.read(12))
            tex.append((w, h, fmt, f.read(size - 12)))
        if f.read():
            raise ValueError("unexpected data after textures")
    meta = [line.split() for line in Path("materials.txt").read_text("ascii").splitlines()]
    if len(meta) != len(batch) or not len(path) or not len(snaps):
        raise ValueError("incomplete Olympic Square export")
    return path, snaps, calls, batch, verts, tex, meta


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


def build():
    path, snaps, calls, batch, verts, tex, meta = load_drive()
    car = batch["f3"] > 0
    cartex = set(batch["f2"][car])
    # Respect opaque materials even if their alpha channel encodes wetness.
    # Alpha-tested cutouts with transparent pixels still use the alpha test.
    modes = {"opaque": 0, "alpha_tested": 1, "source_over": 2, "additive": 3, "alpha_tested_additive": 3}
    blendtex = {int(row[1]) for row in meta if modes[row[2]] >= 2}
    tail = {int(row[1]) for row in meta if row[4] == "2"}
    road = {int(row[1]) for row in meta if row[5] == "1"}
    shadow = {int(row[1]) for row in meta if row[3] == "car_shadow_textured"}
    texblob = []
    for i, rec in enumerate(tex):
        img = decode(*rec).copy()
        if i in shadow:
            img[:, :, 3] = np.uint8(img[:, :, 3] * 0.85)
        if i in cartex and i not in tail | shadow:
            # Bake ambient sky for the high glass. The mobile shader only modulates.
            parts = np.where((batch["f2"] == i) & car)[0]
            offsets = np.concatenate(
                [np.arange(int(batch[j][0]), int(batch[j][0] + batch[j][1])) for j in parts]
            )
            if verts["f0"][offsets, 2].min() > 0.54 and int(img[:, :, 3].mean()) > 100:
                img[:, :, :3] = np.uint8(
                    np.clip(img[:, :, :3].astype("f") * 0.25 + [39, 58, 88], 0, 255)
                )
                img[:, :, 3] = 210
            if len(offsets) > 7500:
                # Approximate a cool sky reflection at grazing angles.
                img[:, :, :3] = np.minimum(255, img[:, :, :3].astype("i") + [12, 12, 4]).astype("u1")
        if i in tail:
            img[:, :, 0] = np.maximum(img[:, :, 0], 146)
            img[:, :, 1] = np.maximum(img[:, :, 1], 14)
            img[:, :, 2] = np.maximum(img[:, :, 2], 14)
        texblob.append(tile(img, 128 if i in cartex or i in road else 64, i in blendtex))
    print("tex MiB", sum(map(len, texblob)) / 1048576)
    origin = np.array([1400, 240, 0], dtype="f")
    path[:, :3] -= origin
    for i in range(3):
        batch["f" + str(i + 4)][~car] -= origin[i]
    isc = np.repeat(car, batch["f1"].astype(int))
    xyz = verts["f0"].copy()
    xyz[~isc] -= origin
    ang = -0.0725
    c, s = np.cos(ang), np.sin(ang)
    ym = xyz[isc, 1].copy()
    zm = xyz[isc, 2].copy()
    xyz[isc, 1] = ym * c + zm * s
    xyz[isc, 2] = zm * c - ym * s
    for j in np.where(car)[0]:
        if meta[j][3] == "car_shadow_textured":
            b = batch[j]
            q = xyz[int(b[0]) : int(b[0] + b[1])]
            q[:, 2] = -0.40
            q[:, 0] *= 1.22
            q[:, 1] = q[:, 1] * 1.2 - 0.19
    print("car bounds", xyz[isc].min(axis=0), xyz[isc].max(axis=0))
    # Saturating rare corrupt UV records prevents wrap in the packed input.
    uv = verts["f1"].reshape(-1, 3, 2)
    uv -= np.floor(uv.mean(1, keepdims=True))
    uv = np.nan_to_num(uv).reshape(-1, 2)
    packed = np.zeros(len(verts), dtype="4i2,2i2,4u1")
    packed["f0"][:, :3] = np.rint(xyz * 32).clip(-32767, 32767)
    packed["f0"][:, 3] = 1
    packed["f1"] = np.rint(uv * 1024).clip(-32767, 32767)
    packed["f2"] = verts["f2"]
    assert packed.itemsize == 16
    # Local vertex indices for each static bank.
    banks = []
    idxs = []
    base = 0
    index = 0
    total = 0
    desc = np.zeros(len(batch), dtype="u4,u4,u4,u4,4f")
    for i in range(len(batch)):
        b = batch[i]
        if b["f0"] + b["f1"] - base > 115000 or i == len(batch) - 1:
            end = i if i < len(batch) - 1 else i + 1
            top = int(batch[end - 1]["f0"] + batch[end - 1]["f1"])
            while True:
                vv, iv = np.unique(packed[base:top].view("V16"), return_inverse=True)
                if len(vv) < 65535:
                    break
                top = int(batch[end - 1]["f0"])
                end -= 1
            assert end > index
            for j in range(index, end):
                x = batch[j]
                desc[j] = (
                    x["f0"],
                    x["f1"],
                    x["f2"] + 1024 * modes[meta[j][2]],
                    total,
                    [x["f4"], x["f5"], x["f6"], x["f7"]],
                )
            total += len(vv)
            banks.append(vv.tobytes())
            idxs.append(iv.astype("<u2").tobytes())
            base = top
            index = end
    assert index == len(batch)
    assert sum(len(b) for b in idxs) == len(verts) * 2
    print("vertices", total, "bank count", len(banks))
    sequence = []

    def order(ix):
        return sorted(
            set(map(int, ix)),
            key=lambda j: (int(desc["f2"][j]) // 1024, int(desc["f3"][j]), int(desc["f2"][j]), j),
        )

    cars = order(np.where(car)[0])
    cars.sort(key=lambda j: 0 if int(batch[j][2]) in shadow else 1)
    # Merge adjacent car ranges, preserving pass, texture and local index bank.
    compact = []
    for i in cars:
        if compact:
            last = desc[compact[-1]]
            if last[0] + last[1] == desc[i][0] and last[2] == desc[i][2] and last[3] == desc[i][3]:
                last[1] += desc[i][1]
                continue
        compact.append(i)
    print("car batches", len(cars), len(compact))
    cars = compact
    assert len(cars) > 1 and int(batch[cars[0]][2]) in shadow and desc[cars[1]][2] < 1024
    lens = []
    for i, sn in enumerate(snaps):
        a = int(sn["f1"])
        b = a + int(sn["f2"])
        mid = path[np.argmin(abs(path[:, 3] - sn["f0"])), :3]
        ids = np.unique(calls[a:b])
        wt = desc["f4"][ids]
        radius = wt[:, 3]
        dist = np.linalg.norm(wt[:, :3] - mid, axis=1) - radius
        ids = ids[dist < np.minimum(186, 56 + radius * 28)]
        seq = order(ids)
        sn["f1"] = len(sequence)
        sn["f2"] = len(seq)
        sequence.extend(seq)
        lens.append(len(seq))
    with Path("square.bin").open("wb") as f:
        f.write(
            struct.pack(
                "<8I",
                0x324C5351,
                len(path),
                len(snaps),
                len(desc),
                len(cars),
                len(sequence),
                total,
                len(verts),
            )
        )
        f.writelines(
            v.tobytes()
            for v in [path, snaps, desc, np.array(cars, dtype="<u4"), np.array(sequence, dtype="<u4")]
        )
        f.writelines(banks + idxs)
        f.write(struct.pack("<I", len(texblob)))
        f.writelines(texblob)
        print("MiB", f.tell() / 1048576, "calls", min(lens), max(lens))


if __name__ == "__main__":
    build()
