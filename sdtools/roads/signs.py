"""Prepare only the direction-dependent scenery from the two retail selections."""

import struct
from collections import Counter

import numpy as np
from textures import decode, tile

modes = {
    "opaque": 0,
    "alpha_tested": 1,
    "source_over": 2,
    "additive": 3,
    "alpha_tested_additive": 3,
}


class Raw:
    def __init__(self, k, side, here, roads):
        d = here / "alternate31" / str(k) if side else here / f"track{k}"
        with (d / "drive.raw").open("rb") as f:

            def get(fmt):
                return np.fromfile(f, fmt, struct.unpack("<I", f.read(4))[0])

            for fmt in ("4f", "f,u4,u4", "u4"):
                get(fmt)
            self.b = get("u4,u4,u4,u4,4f")
            self.v = get("3f,2f,4u1")
            self.img = []
            for i in range(struct.unpack("<I", f.read(4))[0]):
                n, w, h, fmt = struct.unpack("<4I", f.read(16))
                self.img.append((w, h, fmt, f.read(n - 12)))
        self.meta = [r.split() for r in (d / "materials.txt").read_text("ascii").splitlines()]
        self.flags = np.loadtxt(d / "flags31.txt", dtype="u8")
        assert len(self.b) == len(self.meta) and (self.b["f1"] == self.flags[:, 4]).all()
        self.direct = {i for i, f in enumerate(self.flags) if int(f[1]) & 12}
        self.flip = {i for i, g in enumerate(self.b) if not g[3] and int(self.flags[i, 1]) & 0x400}
        self.common = {
            i
            for i, g in enumerate(self.b)
            if not g[3] and i not in self.direct and i not in self.flip
        }
        self.sig = lambda i: (tuple(self.b[i][4]), int(self.b[i][1]), tuple(self.meta[i][2:6]))
        for i in self.direct:
            assert int(self.flags[i][1]) & 12 == (4 << (roads[k][6] ^ side))

    def delta(self, other):
        pool = Counter(map(other.sig, other.common))
        out = self.direct | self.flip
        unused = []
        for i in sorted(self.common):
            sig = self.sig(i)
            if pool[sig]:
                pool[sig] -= 1
            else:
                unused.append(i)
        return out, unused


def fixed(here, k, square):
    return (here / "wide/worlds" / str(k) / "square.bin") if k != 1 else square


def data(here, k, square, folder):
    with fixed(here, k, square).open("rb") as f:
        h = np.fromfile(f, "u4", 8)
        f.seek(16 * h[1] + 12 * h[2], 1)
        b = np.fromfile(f, "u4,u4,u4,u4,4f", h[3])
    if k == 1:
        split = folder.parent / "sight.bin"
        b = np.concatenate(
            [b, np.fromfile(split, b.dtype, int(np.fromfile(split, "u4", 5)[4]), offset=20)]
        )
    return b


def generate(here, k, folder, square, roads):
    a = Raw(k, 0, here, roads)
    b = Raw(k, 1, here, roads)
    cut, old = a.delta(b)
    extra, new = b.delta(a)
    assert not old and all(float(b.b[i][4][3]) < 3 for i in new), (k, old, new)
    assert all(int(b.flags[i][1]) == 0 for i in new)
    extra.update(new)
    ox, oy, unit = roads[k][-3:]
    if k != 1:
        assert (ox, oy, unit) == tuple(
            map(int, (here / f"track{k}/origin.txt").read_text("ascii").split())
        )
    origin = np.array([ox, oy, 0], "f")
    groups = data(here, k, square, folder)
    remove = set()
    missing = []
    if k == 1:
        for i in cut:
            g = a.b[i]
            center = g[4].copy()
            center[:3] -= origin
            rows = np.flatnonzero(
                (groups["f1"] == g[1]) & (abs(groups["f4"] - center).max(axis=1) < 0.003)
            )
            if not len(rows):
                missing.append(i)
            else:
                for j in rows:
                    src = groups[j]
                    same = (
                        (groups["f0"] >= src[0])
                        & (groups["f0"] + groups["f1"] <= src[0] + src[1])
                        & (groups["f3"] == src[3])
                        & (groups["f2"] == src[2])
                    )
                    remove.update(map(int, np.flatnonzero(same)))
    else:
        for i in cut:
            assert a.b[i][0] == groups[i][0] and a.b[i][1] == groups[i][1]
        remove = cut
    path = (
        here / "local/worlds" / str(k) / "paving.bin" if k != 1 else folder.parent / "paving.bin"
    )
    count = np.fromfile(path, "u4", 3)[1]
    assert not (remove & set(map(int, np.fromfile(path, "u4", count, offset=12))))
    records = []
    images = []
    idx = []

    def packed(i):
        g = b.b[i]
        mode = modes[b.meta[i][2]]
        return tile(decode(*b.img[g[2]]), 64, mode >= 2)

    byimage = {int(b.b[i][2]): packed(i) for i in extra}

    def order(i):
        return modes[b.meta[i][2]], int(b.b[i][2]), i

    for i in sorted(extra, key=order):
        start, n, tex, car, box = b.b[i]
        assert not car and int(n) % 3 == 0
        im = byimage[tex]
        if im not in images:
            images.append(im)
        v = b.v[start : start + n]
        xyz = np.rint((v["f0"] - origin) * unit)
        assert abs(xyz).max() <= 32767
        uv = v["f1"]
        uv = uv - np.rint((uv.min(axis=0) + uv.max(axis=0)) * 0.5)
        assert abs(uv).max() <= 31.99
        out = np.empty(n, "4i2,2i2,4u1")
        out["f0"][:, :3] = xyz
        out["f0"][:, 3] = 1
        out["f1"] = np.rint(uv * 1024)
        out["f2"] = v["f2"]
        center = box.copy()
        center[:3] -= origin
        records.append(
            struct.pack("<4I4f", len(idx), int(n), images.index(im), modes[b.meta[i][2]], *center)
        )
        idx.extend(out.view("V16").tolist())
    lookup = dict.fromkeys(idx)
    unique = list(lookup)
    for j, q in enumerate(lookup):
        lookup[q] = j
    assert len(unique) < 65535 and max(remove) < 65535
    packet = struct.pack(
        "<8I",
        0x31335244,
        k,
        roads[k][6] ^ 1,
        len(remove),
        len(records),
        len(images),
        len(unique),
        len(idx),
    )
    packet += (
        np.array(sorted(remove), "<u2").tobytes()
        + b"".join(records)
        + b"".join(images)
        + b"".join(unique)
        + np.asarray([lookup[t] for t in idx], "<u2").tobytes()
    )
    (folder / f"{k}.bin").write_bytes(packet)
    print(
        k,
        "hide",
        len(remove),
        "missing",
        missing[:8],
        "placed",
        len(records),
        "assets",
        len(images),
        "extra",
        len(new),
        "bytes",
        len(packet),
        flush=True,
    )
    assert not missing
