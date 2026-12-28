"""Pack one shop mesh or a single set of four replacement wheels."""

import collections
import struct
from functools import lru_cache

import numpy as np


def readmodel(path):
    with open(path, "rb") as f:

        def ints(n):
            return struct.unpack(f"<{n}I", f.read(n * 4))

        ts = []
        for i in range(ints(1)[0]):
            w, h, fmt, test, blend, n = ints(6)
            raw = f.read(n)
            ts.append((w, h, fmt, test, blend, raw))
        parts = []
        while buf := f.read(24):
            slot, copy, t, n, mode, key = struct.unpack("<6I", buf)
            pivot = struct.unpack("<3f", f.read(12))
            pts = np.fromfile(f, dtype="<f4", count=n * 8).reshape(-1, 8)
            parts.append((slot, copy, t, mode, key, pivot, pts))
        return ts, parts


@lru_cache(maxsize=64)
def tile_order(w, h):
    def morton(v):
        return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2)

    y, x = np.indices((h, w))
    return ((y // 8) * (w // 8) + x // 8) * 64 + 2 * morton(y) + morton(x)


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
    idx = tile_order(w, h)
    out = np.empty(h * w, dtype="<u2")
    out[idx] = color
    return struct.pack("<III", w, h, int(blend)) + out.tobytes()


def packed(pts, uv, rgb, alpha, shine=None):
    a = np.zeros(len(pts), dtype="4i2,4i2,4u1")
    assert np.all(np.abs(pts) < 14)
    a["f0"][:, :3] = np.rint(pts * 2048)
    a["f0"][:, 3] = 1
    uv = uv.reshape(-1, 3, 2)
    uv = uv - np.floor(uv.mean(1, keepdims=True))
    if shine is not None:
        a["f1"][:, 2:] = np.rint(shine * 1024)
    a["f1"][:, :2] = np.rint(uv.reshape(-1, 2) * 1024).clip(-32767, 32767)
    a["f2"][:, :3] = np.clip(rgb, 0, 255)
    a["f2"][:, 3] = np.clip(alpha, 0, 255)
    return a


def quad(x, y, z):
    return np.array(
        [[-x, -y, z], [x, -y, z], [x, y, z], [-x, -y, z], [x, y, z], [-x, y, z]],
        dtype="f",
    )


def card():
    return np.array([[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1]], dtype="f")


def texture_store():
    textures = []

    def image(a, blend=False, limit=128):
        raw = tile(a, limit, blend)
        if raw not in textures:
            textures.append(raw)
        return textures.index(raw)

    return textures, image


def effects(image):
    yy, xx = np.mgrid[-1:1:64j, -1:1:64j]
    a = np.zeros((64, 64, 4), dtype="u1")
    a[:, :, 3] = np.clip((1 - xx**6 - yy**6) * 280, 0, 210)
    # Smooth wraparound light strip. Sampled in the car pass without drawing a second scene.
    v, u = np.mgrid[0:1:64j, 0:1:128j]
    sky = np.zeros((64, 128, 4), dtype="u1")
    sky[:, :, 3] = 255

    def strip(at, width):
        return np.exp(-(((v - at) / width) ** 2))

    def bank(at, width):
        return np.exp(-(((((u - at + 0.5) % 1) - 0.5) / width) ** 2))

    # A repeating night panorama. Reflection directions are baked per vertex;
    # the view vector and light movement are supplied at draw time.
    horizon = 0.59 + 0.014 * np.sin(6.283 * u * 4)
    rim = np.exp(-(((v - horizon) / 0.022) ** 2))
    blocks = (0.5 + 0.5 * np.cos(6.283 * u * 9)) ** 2
    rows = 0.66 * rim + 0.32 * strip(0.51, 0.088) + 0.25 * strip(0.24, 0.09)
    street = (
        bank(0.12, 0.019) + bank(0.16, 0.009) + bank(0.88, 0.026) + bank(0.49, 0.013)
    ) * (0.23 * strip(0.51, 0.24) + strip(0.515, 0.11))
    facades = (bank(0.31, 0.05) + bank(0.69, 0.045) + bank(0.77, 0.012)) * (
        0.77 * strip(0.38, 0.17) + 0.58 * strip(0.53, 0.085)
    )
    windows = blocks * (
        strip(0.335, 0.014) + strip(0.405, 0.013) + 0.85 * strip(0.47, 0.013)
    )
    # Preserve broad cool reflections and reduce the strobing pinpoints on paint.
    energy = (
        rows * (0.72 + 0.28 * blocks) + 0.26 * windows + 0.115 * strip(0.395, 0.087)
    )
    sky[:, :, :3] = np.clip(
        energy[:, :, None] * [151, 199, 251]
        + street[:, :, None] * [255, 221, 166]
        + facades[:, :, None] * [183, 216, 255],
        0,
        255,
    )
    assert image(sky) == 0
    shade = image(a, True)
    # One aligned flare per lens cluster. Soft shoulders, no detached core.
    hot = np.zeros((64, 64, 4), dtype="u1")
    rr = xx * xx + yy * yy
    hot[:, :, :3] = [255, 30, 8]
    hot[:, :, 3] = np.rint(
        np.minimum(
            1, np.exp(-rr * 5) * 0.43 + np.exp(-xx * xx * 9 - yy * yy * 36) * 0.56
        )
        * 255
    )
    rear = image(hot, True)
    hot[:, :, :3] = [226, 237, 255]
    hot[:, :, 3] = np.rint(
        np.minimum(
            1, np.exp(-rr * 5) * 0.42 + np.exp(-xx * xx * 11 - yy * yy * 76) * 0.95
        )
        * 255
    )
    head = image(hot, True)
    flame = np.zeros((64, 64, 4), dtype="u1")
    hotness = np.exp(-(xx**2) * 5 - yy**2 * 4)
    flame[:, :, :3] = np.clip(
        [19, 91, 255] + hotness[:, :, None] * [205, 160, 0], 0, 255
    )
    flame[:, :, 3] = np.uint8(hotness * 235)
    plume = image(flame, True)
    return {"shade": shade, "head": head, "rear": rear, "plume": plume}


def mix(path, ts, parts):
    labels = [(0, 0)]
    baseparts = set()
    applied = {j: (j,) for j in (1, 5, 7, 8, 10, 11, 13, 14, 15)}
    applied.update({2: (2, 15, 18), 6: (6, 15, 18)})
    tags = {}

    def index(s, k):
        if (s, k) not in labels:
            labels.append((s, k))
        return labels.index((s, k))

    for s, _, _, _, _, _, x in parts:
        baseparts.add(id(x))
        if s in applied or s == 18:
            tags[id(x)] = index(2 if s == 18 else s, 0)

    def diffuse(key):
        return (
            np.fromfile(path / f"30_{key}.rgba", "u1")
            .reshape(512, 512, 4)[:, :, :3]
            .astype("i2")
        )

    dark = diffuse(3099377122)
    silver = diffuse(3099377123)
    changed = np.max(abs(silver - dark), axis=2) > 4
    y, x = np.indices(changed.shape)

    def m(z):
        return (z & 1) | ((z & 2) << 1) | ((z & 4) << 2)

    assert changed.sum() > 20000
    order = ((y // 8) * 64 + x // 8) * 64 + m(y) * 2 + m(x)
    mask = np.zeros(512 * 512, dtype=np.uint8)
    mask[order[changed]] = np.clip(silver.mean(axis=2)[changed] * 255 / 200, 1, 255)
    for a, b in [
        line.split() for line in (path / "parts.txt").read_text().splitlines()
    ]:
        slot = int(a)
        part = int(b)
        if slot in (0, 30):
            continue
        group = applied[slot]
        textures, items = readmodel(path / (a + "_" + b + ".raw"))
        for s, c, t, mode, k, pv, x in items:
            if not s in group or t >= len(textures):
                continue
            texture = textures[t]
            if texture[:2] in ((512, 512), (0, 0)):
                texture = next(z for z in ts if z[:2] == (512, 512))
            if texture not in ts:
                ts.append(texture)
            parts.append((s, c, ts.index(texture), mode, k, pv, x))
            tags[id(x)] = index(
                119
                if slot == 2 and s == 15
                else 118
                if slot == 6 and s == 15
                else slot,
                part,
            )
    # The engine is a preview-only slot. The authored HOSES material has
    # no texture. Give it a white texel for the hardware paint modulator.
    for tier in range(1, 4):
        file = path / f"12_{tier}.raw"
        textures, items = readmodel(file)
        assert items
        for s, c, t, mode, k, pv, x in items:
            assert s == 12
            if k == 0x02EE77E1 or t == 0xFFFFFFFF:
                texture = (8, 16, 0, 0, 0, bytes([255]) * 512)
            else:
                assert t < len(textures) and textures[t][0]
                texture = textures[t]
            if texture not in ts:
                ts.append(texture)
            parts.append((s, c, ts.index(texture), mode, k, pv, x))
            tags[id(x)] = index(12, tier)
    return tags, labels, baseparts, mask


def geometry(ts, parts, buckets, image, tags, wheels=False):
    piv = np.zeros((4, 3), dtype="<f4")
    for slot, c, t, mode, key, pv, x in parts:
        if t >= len(ts):
            continue
        w, h, fmt, test, blend, raw = ts[t]
        assert fmt == 0
        img = np.frombuffer(raw, "u1", w * h * 4).reshape(h, w, 4).copy()
        if blend and not img[:, :, 3].any():
            continue
        pos = x[:, :3].copy()
        nx, ny, nz = x[:, 5:8].T
        lighting = np.clip(0.67 + 0.27 * nz + 0.095 * nx - 0.08 * ny, 0.34, 1)
        col = lighting[:, None] * [245, 248, 255]
        coat = 0
        bone = 0
        alpha = 255
        cap = 128
        if slot in (16, 17):
            piv[c] = [-pv[1], pv[0], pv[2]]
            bone = 1 + c + (4 if slot == 16 else 0)
            if slot == 17:
                tire = np.hypot(pos[:, 1] - pv[0], pos[:, 2] - pv[2])
                # Keep the molded tire dark while preserving bright metallic spokes.
                rim = tire < 0.235
                if len(x) < 100:
                    rim[:] = False
                col[~rim] *= 0.48
                if key == 0x78743CA1:
                    # Retain tread and sidewall relief without lighting rubber like chrome.
                    col = np.clip(
                        (0.58 + 0.22 * nz + 0.08 * np.abs(nx))[:, None]
                        * [223, 230, 248],
                        0,
                        255,
                    )
                if (
                    (key != 0x78743CA1 and len(x) >= 60)
                    if wheels
                    else key == 0x22719FA9
                ):
                    col = np.clip(
                        (0.34 + 0.62 * np.abs(nx) + 0.23 * nz)[:, None]
                        * [245, 248, 255],
                        0,
                        255,
                    )
                    img[:, :, :3] = np.clip(
                        img[:, :, :3].astype(int) * 1.12 + 8, 0, 255
                    )
                    coat = 5
        elif slot == 12:
            cap = 256
        elif w >= 512:
            cap = (
                512
                if t == next(i for i, v in enumerate(ts) if v[:2] == (512, 512))
                else 256
            )
            coat = 1
            # Gloss strength is independent of the base paint. Leave the underbody dark.
            alpha = np.clip(
                73 + 39 * np.exp(-(((nz - 0.29) / 0.29) ** 2)) + 17 * nz, 0, 134
            ) * np.clip(0.85 + nz * 2.2, 0.06, 1)
            col = np.clip(
                (0.65 + 0.30 * nz + 0.085 * nx - 0.072 * ny)[:, None] * [255, 251, 249],
                59,
                255,
            )
        elif slot == 14 and not blend:
            img[:, :, :3] = np.maximum(img[:, :, :3], [148, 9, 6])
            col[:] = [255, 229, 215]
            coat = 2
        elif slot == 14 and blend:
            img[:, :, 3] = np.minimum(img[:, :, 3], 68)
        elif slot == 13:
            img[:, :, :3] = np.maximum(img[:, :, :3], [109, 122, 141])
            col[:] = 255
        elif slot == 0 and blend and w == h and pos[:, 2].min() > 0.38:
            coat = 7
            img[:, :, :3] = np.clip(img[:, :, :3] * 0.21 + [11, 27, 46], 0, 255)
            img[:, :, 3] = np.minimum(img[:, :, 3], 211)
            col[:] = np.clip((pos[:, 2:3] - 0.28) * 0.99 + 0.25, 0.3, 1) * [
                242,
                250,
                255,
            ]
        idx = image(img, bool(blend), cap)
        b = 3 if blend == 2 else 2 if blend else 1 if test else 0
        gloss = None
        if coat in (1, 5, 7):
            # Unwrap azimuth around the first vertex so the panorama's seam does
            # not smear over the roof. Pull poles towards a stable planar projection.
            planar = 0.09 * pos[:, 0] + 0.065 * pos[:, 1]
            az = np.arctan2(nx, -ny) / (2 * np.pi)
            az = np.where(nz > 0.96, planar, az).reshape(-1, 3)
            az -= np.rint(az - az[:, :1])
            gloss = np.stack(
                [
                    2 * az.ravel() + 0.063 * pos[:, 0] + 0.038 * pos[:, 1],
                    np.clip(0.319 + 0.56 * nz + 0.073 * pos[:, 2], 0.11, 0.93),
                ],
                axis=1,
            )
        color_slot = (
            37
            if slot == 12 and key == 0x02EE77E1
            else 38
            if slot == 11 and key == 0xD6D6080A
            else 39
            if key in (0xA3186E2B, 0xD6640DFF)
            else 40
            if slot == 15 and key == 0x3B3A1F8D
            else 0
        )
        buckets[
            (b, idx, bone, coat + 16 * tags.get(id(x), 0) + 4096 * color_slot)
        ].append(packed(pos, x[:, 3:5], col, alpha, gloss))
    return piv


def serialize(buckets, piv):
    draws = []
    blocks = []
    count = 0
    for b, t, bone, coat in sorted(
        buckets, key=lambda a: (a[3] != 9, a[0], a[2], a[1])
    ):
        packed_part = np.concatenate(buckets[b, t, bone, coat])
        draws.append((count, len(packed_part), b * 1024 + t, bone + 16 * coat))
        blocks.append(packed_part)
        count += len(packed_part)
    raw = np.concatenate(blocks)
    vv, ii = np.unique(raw.view("V20"), return_inverse=True)
    assert len(vv) < 65535 and vv[ii].tobytes() == raw.tobytes()
    return (
        struct.pack("<3I", len(vv), count, len(draws))
        + piv.tobytes()
        + np.array(draws, "<u4").tobytes()
        + vv.tobytes()
        + ii.astype("<u2").tobytes()
    )


def body(path):
    textures, image = texture_store()
    sprites = effects(image)
    ts, parts = readmodel(path / "0_0.raw")
    tags, labels, baseparts, mask = mix(path, ts, parts)
    buckets = collections.defaultdict(list)
    low = np.concatenate(
        [x[:, :3] for s, c, t, m, k, p, x in parts if id(x) in baseparts]
    )
    size = np.max(abs(low), 0)
    buckets[(2, sprites["shade"], 0, 9)].append(
        packed(
            quad(size[0] * 1.27, size[1] * 1.18, low[:, 2].min() + 0.062),
            card(),
            255,
            225,
        )
    )
    piv = geometry(ts, parts, buckets, image, tags)
    centers = {}
    for line in (path / "markers.txt").read_text("ascii").splitlines():
        if not line.startswith("lamp "):
            continue
        _, group, fwd, left, up, *_ = line.split()
        g = int(group)
        if g > 3:
            continue
        side = 1 if g < 2 else -1
        cen = np.array([-float(left), float(fwd) + side * 0.076, float(up)])
        centers.setdefault(g, []).append(cen)
    for g, axes in centers.items():
        ishead = g < 2
        center = np.mean(axes, 0)
        # Place the flare outside the actual lens, including its glass cover.
        front = 1 if ishead else -1
        lens = np.concatenate(
            [
                x[:, :3]
                for slot, c, t, m, k, p, x in parts
                if (id(x) in baseparts) and slot == (13 if ishead else 14)
            ]
        )
        near = lens[
            (abs(lens[:, 0] - center[0]) < 0.18) & (abs(lens[:, 2] - center[2]) < 0.115)
        ]
        if len(near):
            center[1] = front * (np.max(front * near[:, 1]) + 0.035)
        q = quad(0.48 if ishead else 0.37, 0.296 if ishead else 0.211, 0)[
            :, [0, 2, 1]
        ].copy()
        q += center
        mode = 4 if ishead else 3
        buckets[(3, sprites["head" if ishead else "rear"], 0, mode)].append(
            packed(q, card(), 255, 242 if ishead else 195)
        )
    pipe = np.concatenate(
        [
            x[:, :3]
            for slot, c, t, m, k, pv, x in parts
            if id(x) in baseparts and slot == 15
        ]
    )
    tip = pipe[pipe[:, 1] < pipe[:, 1].min() + 0.022]
    center = (tip.max(0) + tip.min(0)) * 0.5
    for variant, length in enumerate([0.90, 1.22]):
        for direction in [0, 1]:
            q = quad(0.112, length / 2, 0)
            q[:, 0] *= np.where(q[:, 1] > 0, 0.62, 1.05)
            if direction:
                q = q[:, [2, 1, 0]]
            q += center + [0, -length * 0.42, 0]
            buckets[(3, sprites["plume"], 0, 10 + variant)].append(
                packed(q, card(), 255, 234)
            )
        q = quad(0.149, 0.149, 0)[:, [0, 2, 1]].copy() + center + [0, -0.045, 0]
        buckets[(3, sprites["plume"], 0, 10 + variant)].append(
            packed(q, card(), 255, 238)
        )
    model = serialize(buckets, piv)
    nv, ni, nd = struct.unpack_from("<III", model)
    assert 0 < nv <= 65535 - 4500 and ni < 350000 and nd < 1024 and len(labels) < 256
    indices = [0]
    for j in range(nd):
        _first, _n, tex, code = struct.unpack_from("<4I", model, 60 + 16 * j)
        if tex % 1024 not in indices:
            indices.append(tex % 1024)
        assert (code >> 8) & 255 < len(labels)
    body = [k for k in indices if struct.unpack_from("<II", textures[k]) == (512, 512)]
    assert len(body) == 1 and struct.unpack_from("<I", textures[body[0]], 8)[0] == 0
    data = bytearray(model)
    for i in range(nd):
        t = struct.unpack_from("<I", model, 68 + 16 * i)[0]
        struct.pack_into(
            "<I", data, 68 + 16 * i, t // 1024 * 1024 + indices.index(t % 1024)
        )
    binary = (
        struct.pack("<II", 0x3144464E, len(indices))
        + b"".join(textures[i] for i in indices)
        + data
    )
    binary += struct.pack("<III", 0x33425244, len(labels), indices.index(body[0]))
    binary += b"".join(struct.pack("<II", *k) for k in labels) + mask.tobytes()
    return binary


def wheel(file):
    ts, parts = readmodel(file)
    assert parts and all(p[0] == 17 for p in parts)
    textures, image = texture_store()
    buckets = collections.defaultdict(list)
    piv = geometry(ts, parts, buckets, image, {}, wheels=True)
    assert all(np.any(piv, axis=1)) and {k[2] for k in buckets} == {1, 2, 3, 4}
    model = serialize(buckets, piv)
    v, i, d = struct.unpack_from("<III", model)
    assert 0 < v <= 3300 and 0 < i <= 7200 and 0 < d <= 32 and 0 < len(textures) <= 2
    return b"".join(textures) + model, len(textures)
