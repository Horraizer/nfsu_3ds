"""Bake body kits, wings and wheels from the local M3 add-on."""

import collections
import io
import struct

import numpy as np
from model import card, effects, packed, quad, readmodel, texture_store


def mesh(f):
    name = f.read(64).split(b"\0")[0].decode("ascii")
    n, t, m = struct.unpack("<III", f.read(12))
    raw = np.frombuffer(f.read(n * 36), "<f4").reshape(-1, 9)
    idx = np.frombuffer(f.read(t * 6), "<u2")
    mat = np.frombuffer(f.read(m * 20), "<u4").reshape(-1, 5)
    assert idx.max() < n
    return name, raw, idx, mat


def build(root, supra, dest):
    f = io.BytesIO((root / "M3GTR.bin").read_bytes())
    assert f.read(8) == b"M3GTR03\0"
    nt, nm = struct.unpack("<II", f.read(8))
    imgs = []
    for i in range(nt):
        w, h = struct.unpack("<II", f.read(8))
        imgs.append(np.frombuffer(f.read(w * h * 4), "u1").reshape(h, w, 4))
    meshes = [mesh(f) for i in range(nm)]
    tail = f.read()
    g = io.BytesIO((root / "M3GTR.garage.bin").read_bytes())
    sizes = [struct.unpack("<I", g.read(36)[:4])[0] for i in range(95)]
    bits = {i + 1: mesh(io.BytesIO(g.read(n))) for i, n in enumerate(sizes) if n}
    assert not g.read()

    textures, image = texture_store()
    ctx = effects(image)
    ts, parts = readmodel(supra / "0_0.raw")
    plate = next(t for slot, c, t, m, k, p, x in parts if k == 0x4C95C6F8)
    w, h, fmt, _test, _blend, raw = ts[plate]
    assert fmt == 0
    slots = {
        i: image(
            imgs[i],
            i in (9, 10),
            512 if i == 0 else 256 if i in (1, 3, 4, 5, 6) else 128,
        )
        for i in range(12)
    }
    slots[12] = image(np.frombuffer(raw, "u1").reshape(h, w, 4))
    slots[13] = image(imgs[12])
    assert image(imgs[13], False, 256) != slots[6]
    # The brake transition needs two adjacent textures, not a material swap.
    lit = textures.pop()
    textures.insert(slots[6] + 1, lit)
    for i, value in slots.items():
        if value > slots[6]:
            slots[i] = value + 1
    y, x = np.indices((64, 64))
    warp = (x // 2 + y // 2) % 4 < 2
    level = np.where(warp, 44, 23) + 8 * (np.where(warp, x, y) & 1)
    slots[14] = image(
        np.stack([level, level + 2, level + 4, level * 0 + 255], 2).astype("u1")
    )
    pivot = np.array(
        [
            [-0.804, 1.35, 0.1553],
            [0.804, 1.35, 0.1553],
            [0.8015, -1.38, 0.157],
            [-0.8015, -1.38, 0.157],
        ],
        "<f4",
    )
    batches = collections.defaultdict(list)
    variants = collections.defaultdict(dict)

    def add(part, body=-1, wing=0):
        name, v, idx, mat = part
        tire = "_TIRE_" in name
        brake = "_BRAKE_" in name
        for i in range(4 if tire or brake else 1):
            if brake and ("_FRONT_" in name) != (i < 2):
                continue
            bone = 1 + i if tire else 5 + i if brake else 0
            for kind, key, flags, first, count in mat:
                pts = v[idx[first : first + count]]
                X, Y, Z, nx, ny, nz, _, _u, _vv = pts.T
                if bone:
                    side = 1 if i in (0, 3) else -1
                    scale = (19 * 0.0254 * 0.5 + 0.255 * 0.4) / 0.324 if tire else 1.0
                    pos = np.stack(
                        [
                            side * (Y - (0.921 if tire else 0.838)),
                            pivot[i, 1] - side * X * scale,
                            pivot[i, 2] + Z * scale,
                        ],
                        1,
                    )
                    nx, ny = side * ny, -side * nx
                else:
                    pos = np.stack([-Y, X - 0.21, Z], 1)
                    nx, ny = -ny, nx
                rgb = np.clip(0.68 + 0.26 * nz + 0.075 * nx - 0.08 * ny, 0.33, 1)[
                    :, None
                ] * [247, 249, 255]
                mode, coat, alpha, gloss = 0, 0, 255, None
                if kind == 0:
                    coat = 1
                    alpha = np.clip(
                        35 + 24 * np.exp(-(((nz - 0.24) / 0.33) ** 2)), 0, 62
                    ) * np.clip(0.83 + 2 * nz, 0.1, 1)
                    rgb = np.clip(
                        (0.77 + 0.215 * nz + 0.074 * nx - 0.064 * ny)[:, None]
                        * [252, 253, 255],
                        67,
                        255,
                    )
                elif kind == 4:
                    mode = 1
                elif kind == 5:
                    rgb = 255
                elif kind == 6:
                    coat = 6
                    rgb = 255
                elif kind == 7:
                    coat = 5
                elif kind in (9, 10):
                    mode = 2
                    coat = 7 if kind == 9 else 0
                    rgb = 245
                if coat in (1, 5, 7):
                    az = np.arctan2(nx, -ny) / (2 * np.pi)
                    az = np.where(
                        nz > 0.96, 0.09 * pos[:, 0] + 0.065 * pos[:, 1], az
                    ).reshape(-1, 3)
                    az -= np.rint(az - az[:, :1])
                    gloss = np.stack(
                        [
                            2 * az.ravel() + 0.063 * pos[:, 0] + 0.038 * pos[:, 1],
                            np.clip(0.319 + 0.56 * nz + 0.073 * pos[:, 2], 0.11, 0.93),
                        ],
                        1,
                    )
                out = packed(pos, pts[:, 7:9], rgb, alpha, gloss)
                group = mode, slots[kind], bone, coat
                if body >= 0:
                    # Group identical packed triangles by the exact set of kits using them.
                    # Preserve duplicate triangles if they occur within the same kit.
                    data = out.tobytes()
                    for tri, n in collections.Counter(
                        data[j : j + 60] for j in range(0, len(data), 60)
                    ).items():
                        for repeat in range(n):
                            k = (tri, repeat)
                            variants[group][k] = variants[group].get(k, 0) | (1 << body)
                else:
                    batches[(*group, 0, wing)].append(out.tobytes())

    for i in range(16):
        add(bits[i] if i else meshes[0], body=i)
    for group, table in variants.items():
        for (tri, _), mask in table.items():
            batches[(*group, mask, 0)].append(tri)
    for i in range(1, 21):
        add(bits[75 + i], wing=i)
    for part in meshes[1:]:
        add(part)

    def sprite(tex, coat, p, a=255, mode=3):
        batches[mode, ctx[tex], 0, coat, 0, 0].append(
            packed(p, card(), 255, a).tobytes()
        )

    sprite("shade", 9, quad(1.17, 2.68, -0.128), 225, 2)
    anchors = np.frombuffer(tail, "<f4").reshape(6, 17)[:, -4:-1]
    for i, (x, y, z) in enumerate(anchors[:4]):
        front = i < 2
        at = [-y, 2.10 if front else -2.255, z]
        q = quad(0.46 if front else 0.34, 0.285 if front else 0.207, 0)[
            :, [0, 2, 1]
        ].copy()
        sprite(
            "head" if front else "rear",
            4 if front else 3,
            q + at,
            241 if front else 185,
        )
    for x, y, z in anchors[4:]:
        for i, length in enumerate([0.72, 0.99]):
            for direction in [0, 1]:
                q = quad(length / 2, 0.078, 0)
                if direction:
                    q = q[:, [0, 2, 1]]
                sprite("plume", 10 + i, q + [-y + 0.43 * length, x - 0.21, z], 225)
    draws = []
    blocks = []
    n = 0
    for k in sorted(batches, key=lambda k: (k[3] != 9, k[0], k[2], k[1])):
        mode, t, bone, coat, mask, wing = k
        b = b"".join(batches[k])
        count = len(b) // 20
        draws.append(
            (n, count, mode * 1024 + t, bone + 16 * coat + (mask << 8) + (wing << 24))
        )
        n += count
        blocks.append(b)
    data = b"".join(blocks)
    vv, ii = np.unique(np.frombuffer(data, "V20"), return_inverse=True)
    assert (
        len(vv) < 65535
        and n < 350000
        and len(draws) < 1024
        and vv[ii].tobytes() == data
    )
    for body in range(16):
        target = bits[body] if body else meshes[0]
        assert sum(
            count for _, count, _, bank in draws if bank & (1 << (body + 8))
        ) == len(target[2])
    for wing in range(1, 21):
        assert sum(count for _, count, _, bank in draws if bank >> 24 == wing) == len(
            bits[75 + wing][2]
        )
    header = struct.pack("<II", 0x3144464E, len(textures)) + b"".join(textures)
    cooked = (
        struct.pack("<3I", len(vv), n, len(draws))
        + pivot.tobytes()
        + np.array(draws, "<u4").tobytes()
        + vv.tobytes()
        + ii.astype("<u2").tobytes()
    )
    dest.mkdir(exist_ok=True)
    (dest / "cars.bin").write_bytes(header + cooked)
    print("BMW", len(header), len(cooked), len(vv), n, len(draws))
