"""Store oversize background geometry in separate banks, preserving the foreground."""

import struct

import numpy as np
from textures import decode, tile


def sharp_layers(here, f, active, b, orig, square, offset, k):
    if not len(active):
        return square[offset:]
    n = struct.unpack_from("<I", square, offset)[0]
    stride = 1024 if n <= 1024 else 2048
    p = offset + 4
    blocks = []
    for i in range(n):
        w, h, _ = struct.unpack_from("<3I", square, p)
        end = p + 12 + w * h * 2
        blocks.append(square[p:end])
        p = end
    assert p == len(square)
    want = {int(orig[i][2]): int(b[i][2]) % stride for i in active if int(b[i][2]) // stride == 1}
    if not want:
        return square[offset:]
    slots = list(map(int, (here / f"track{k}/map.txt").read_text("ascii").split()))
    for i in range(struct.unpack("<I", f.read(4))[0]):
        size, w, h, fmt = struct.unpack("<4I", f.read(16))
        if i not in want:
            f.seek(size - 12, 1)
            continue
        to = want[i]
        assert slots[i] == to and slots.count(to) == 1
        old = blocks[to]
        assert struct.unpack_from("<I", old, 8)[0] == 0
        candidate = tile(decode(w, h, fmt, f.read(size - 12)), 256, False)
        if len(candidate) > len(old):
            blocks[to] = candidate
    return struct.pack("<I", n) + b"".join(blocks)


def encode(here, k, roads):
    folder = here / "wide"
    loc = here / "local/worlds" / str(k)
    dst = folder / "worlds" / str(k)
    dst.mkdir(parents=True, exist_ok=True)
    square = bytearray((loc / "square.bin").read_bytes())
    _, npth, ns, nb, nc, ncall, nv, ni = struct.unpack_from("<8I", square)
    pos = 32 + npth * 16 + ns * 12
    b = np.frombuffer(square, "u4,u4,u4,u4,4f", nb, pos)
    pos += nb * 32 + nc * 4
    ids = np.frombuffer(square, "u4", ncall, pos)
    pos += ncall * 4
    v = np.frombuffer(square, "4i2,2i2,4u1", nv, pos)
    ix = np.frombuffer(square, "u2", ni, pos + nv * 16)
    with (here / f"track{k}/drive.raw").open("rb") as f:

        def arr(fmt):
            return np.fromfile(f, fmt, struct.unpack("<I", f.read(4))[0])

        for fmt in ("4f", "f,u4,u4", "u4"):
            arr(fmt)
        orig = arr("u4,u4,u4,u4,4f")
        xyz = arr("3f,2f,4u1")["f0"]
        texpos = f.tell()
    ox, oy, scale = roads[k][-3:]
    xyz[:, :2] -= np.array([ox, oy], dtype="f")
    assert np.isfinite(xyz).all()
    peak = np.maximum.reduceat(np.abs(xyz).max(axis=1), orig["f0"])
    used = np.zeros(nb, "bool")
    used[ids] = True
    sky = here / "worlds" / str(k) / "sky.bin"
    if sky.exists():
        used[np.fromfile(sky, "<u2", offset=(ns + 1) * 4)] = True
    count = int.from_bytes((loc / "paving.bin").read_bytes()[4:8], "little")
    pavement = np.fromfile(loc / "paving.bin", "u4", count=count, offset=12)
    extra = (np.rint(peak * scale) > 32767) & (orig["f3"] == 0)
    active = np.where(extra & used)[0]
    assert not np.intersect1d(active, pavement).size
    assert not np.any(orig["f3"][active])
    # The live draw list is the union of every near station and every skyline list.
    # Keep disabled source rows for stable IDs but do not create GPU banks for them.
    far = []
    for j in active:
        first, n, _, bank, box = b[j]
        assert first == orig[j][0] and n == orig[j][1] and box[3] > 300
        sel = slice(first, first + n)
        verts = v[bank + ix[sel].astype("u4")].copy()
        points = np.rint(xyz[sel] * 4)
        assert np.abs(points).max() <= 32767
        verts["f0"][:, :3] = points
        assert np.max(np.abs(verts["f0"][:, :3] * 0.25 - xyz[sel])) <= 0.125
        far.append(verts)
    tail = b""
    if far:
        flat = np.concatenate(far)
        data, remap = np.unique(flat.view("V16"), return_inverse=True)
        remap = remap.ravel()
        assert len(data) < 65535 and nv + len(data) <= 2000000
        tail = data.tobytes()
        start = 0
        for j in active:
            first, n, _, _, _ = b[j]
            ix[first : first + n] = remap[start : start + n]
            b[j][3] = nv
            start += n
        assert start == len(remap)
        struct.pack_into("<I", square, 24, nv + len(data))
        print(k, "groups", len(active), "extra bytes", len(tail))
    offset = pos + nv * 16
    texstart = offset + 2 * ni
    with (here / f"track{k}/drive.raw").open("rb") as raw:
        raw.seek(texpos)
        textures = sharp_layers(here, raw, active, b, orig, square, texstart, k)
    with (dst / "square.bin").open("wb") as f:
        f.write(square[:offset])
        f.write(tail)
        f.write(square[offset:texstart])
        f.write(textures)
        f.write(struct.pack("<I", nv if tail else 0xFFFFFFFF))
    return (k, int(extra.sum()), len(active), len(tail))
