import struct

import numpy as np


def word(b, i=0):
    return struct.unpack_from("<I", b, i)[0]


def mesh(f):
    h = struct.unpack("<8I", f.read(32))
    f.seek(16 * h[1] + 12 * h[2], 1)
    b = np.fromfile(f, "u4,u4,u4,u4,4f", h[3])
    f.seek(4 * h[4], 1)
    act = np.unique(np.fromfile(f, "u4", h[5]))
    v = np.fromfile(f, "4i2,2i2,4u1", h[6])
    ix = np.fromfile(f, "u2", h[7])
    n = struct.unpack("<I", f.read(4))[0]
    return b, act, v, ix, n


def patches(p, d, pavement):
    k = p.parent.name
    hits = []
    data = bytearray()
    with p.open("rb") as f:
        b, a, v, i, _ = mesh(f)
    lim = (abs(v["f1"]) == 32767).any(1)
    if not lim.any():
        return
    q = b[a]
    groups = np.repeat(a, q["f1"].astype(int))
    ix = np.arange(len(groups)) + np.repeat(
        q["f0"].astype(int) - (np.cumsum(q["f1"], dtype="int64") - q["f1"]), q["f1"].astype(int)
    )
    ind = b["f3"][groups] + i[ix]
    bad = np.unique(groups[lim[ind]])
    if not len(bad):
        return
    with (d / "drive.raw").open("rb") as f:

        def arr(fmt):
            return np.fromfile(f, fmt, struct.unpack("<I", f.read(4))[0])

        for fmt in ("4f", "f,u4,u4", "u4"):
            arr(fmt)
        orig = arr("u4,u4,u4,u4,4f")
        raw = arr("3f,2f,4u1")
    patches = []
    vc = 0
    for x in bad:
        r = b[x]
        o = orig[x]
        if o["f1"] != r["f1"]:
            continue
        vv = v["f1"][r["f3"] + i[r["f0"] : r["f0"] + r["f1"]].astype("u4")] / 1024
        uv = raw["f1"][o["f0"] : o["f0"] + o["f1"]]
        diff = np.abs(np.diff((uv - vv).reshape(-1, 3, 2), axis=1)).max(axis=(1, 2))
        idx = r["f3"] + i[r["f0"] : r["f0"] + r["f1"]].astype("u4")
        ox, oy, sc = map(int, (d / "origin.txt").read_text("ascii").split())
        xyz = raw["f0"][o["f0"] : o["f0"] + o["f1"]] - [ox, oy, 0]
        if np.min([np.abs(v["f0"][idx, :3] - xyz * S).max() for S in [sc, 4]]) > 0.501:
            continue
        if not (diff > 0.002).any():
            continue
        # Copy only geometry already matched to both the active pack and the source.
        count = len(idx)
        vert = np.zeros(count, dtype="4i2,2f,4u1")
        vert["f0"] = v["f0"][idx]
        vert["f2"] = v["f2"][idx]
        vert["f1"] = v["f1"][idx]
        for j in np.flatnonzero(diff > 0.002):
            src = uv[3 * j : 3 * j + 3].astype("f")
            fixed = src - np.rint((src.max(0) + src.min(0)) * 0.5)
            vert["f1"][3 * j : 3 * j + 3] = fixed * 1024
            hits.append((k, x, j))
        err = np.max(np.abs(np.diff((uv - vert["f1"] / 1024).reshape(-1, 3, 2), axis=1)))
        assert err <= 0.002 and np.isfinite(vert["f1"]).all(), (k, x, err)
        assert (vert["f0"][:, 3] == 1).all()
        patches.append((int(x), int(r["f0"]), int(r["f1"]), int(r["f3"]), vert))
        vc += count
    if not patches:
        return
    assert vc < 65535
    pave = pavement.read_bytes()
    floor = np.frombuffer(pave, dtype="<u4", count=word(pave, 4), offset=12)
    parents = np.sort(b[floor], order="f0")
    lookup = {}
    seen = set()
    for x, off, count, bank, vert in patches:
        j = np.searchsorted(parents["f0"], off, side="right") - 1
        if (
            j < 0
            or parents[j]["f0"] + parents[j]["f1"] < off + count
            or bank != parents[j]["f3"]
            or b[x]["f2"] != parents[j]["f2"]
        ):
            continue
        for u in range(0, count, 3):
            orig = i[off + u : off + u + 3]
            part = vert[u : u + 3]
            if np.array_equal(part["f1"], v["f1"][bank + orig.astype("u4")]):
                continue
            token = (bank, int(b[x]["f2"]), orig.tobytes())
            if token in lookup:
                assert np.array_equal(lookup[token], part)
            lookup[token] = part
    if lookup:
        pos = 12 + len(floor) * 4
        for _ in range(word(pave, 8)):
            pos += 16 + 2 * word(pave, pos + 4) * word(pave, pos + 8)
        pos += 2 * 128 * 256 * 4
        nt, ni = struct.unpack_from("<II", pave, pos)
        pos += 8
        tiles = np.frombuffer(pave, b.dtype, count=nt, offset=pos)
        pos += nt * 32
        order = np.frombuffer(pave, "<u2", count=ni, offset=pos)
        pairs = {a[:2] for a in lookup}
        for t, r in enumerate(tiles):
            off, count, tex, bank = map(int, list(r)[:4])
            if (bank, tex) not in pairs:
                continue
            face = order[off : off + count]
            vert = None
            for u in range(0, count, 3):
                token = (bank, tex, face[u : u + 3].tobytes())
                if token not in lookup:
                    continue
                if vert is None:
                    ix = bank + face.astype("u4")
                    vert = np.zeros(count, dtype="4i2,2f,4u1")
                    for field in v.dtype.names:
                        vert[field] = v[field][ix]
                vert[u : u + 3] = lookup[token]
                seen.add(token)
            if vert is not None:
                patches.append((len(b) + t, off, count, bank, vert))
                vc += count
        print("paving", k, len(seen), len(lookup), "tiles", sum(t[0] >= len(b) for t in patches))
        assert seen == set(lookup)
    assert vc < 65535
    with p.open("rb") as f:
        f.seek(-4, 2)
        backdrop = word(f.read(4))
    assert all(t[3] != backdrop for t in patches)
    for x, off, count, bank, _ in patches:
        data.extend(struct.pack("<4I", x, off, count, bank))
    for *_, vert in patches:
        data.extend(vert.tobytes())

    return len(patches), vc, len(b), data
