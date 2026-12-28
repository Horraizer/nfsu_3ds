"""Bake player, rival and traffic draws from the grid scene."""

import collections
import os
import struct
from pathlib import Path

import numpy as np
from tiles import tile

racers = int(os.getenv("GRID_RACERS", "4"))


def readmodel(id):
    with open(f"model{id}.raw", "rb") as f:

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


textures = []


def image(a, blend=False, limit=128):
    raw = tile(a, limit, blend)
    if raw not in textures:
        textures.append(raw)
    return textures.index(raw)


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
    return np.array([[-x, -y, z], [x, -y, z], [x, y, z], [-x, -y, z], [x, y, z], [-x, y, z]], dtype="f")


def card():
    return np.array([[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1]], dtype="f")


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
street = (bank(0.12, 0.019) + bank(0.16, 0.009) + bank(0.88, 0.026) + bank(0.49, 0.013)) * (
    0.23 * strip(0.51, 0.24) + strip(0.515, 0.11)
)
facades = (bank(0.31, 0.05) + bank(0.69, 0.045) + bank(0.77, 0.012)) * (
    0.77 * strip(0.38, 0.17) + 0.58 * strip(0.53, 0.085)
)
windows = blocks * (strip(0.335, 0.014) + strip(0.405, 0.013) + 0.85 * strip(0.47, 0.013))
# Preserve broad cool reflections and reduce the strobing pinpoints on paint.
energy = rows * (0.72 + 0.28 * blocks) + 0.26 * windows + 0.115 * strip(0.395, 0.087)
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
    np.minimum(1, np.exp(-rr * 5) * 0.43 + np.exp(-xx * xx * 9 - yy * yy * 36) * 0.56) * 255
)
rear = image(hot, True)
hot[:, :, :3] = [226, 237, 255]
hot[:, :, 3] = np.rint(
    np.minimum(1, np.exp(-rr * 5) * 0.42 + np.exp(-xx * xx * 11 - yy * yy * 76) * 0.95) * 255
)
head = image(hot, True)


def wheel_lod(parts, ts):
    # Orthographic bake of the model's own right wheel for distant cars.
    im = np.zeros((64, 64, 4), dtype="u1")
    depth = np.full((64, 64), -2.0)
    row, col = np.mgrid[0:64, 0:64]
    dx = (col - 31.5) / 31.5
    dz = (31.5 - row) / 31.5
    radius = np.hypot(dx, dz)
    im[radius < 1] = [25, 25, 29, 255]
    im[radius < 0.79] = [44, 44, 49, 255]
    for slot, c, t, m, k, pv, x in parts:
        if slot != 17 or c != 1 or t >= len(ts):
            continue
        w, h, _fmt, _test, _blend, raw = ts[t]
        img = np.frombuffer(raw, "u1", w * h * 4).reshape(h, w, 4)
        if len(x) < 500:
            continue
        for tri in x.reshape(-1, 3, 8):
            a, b, c = tri[:, 1:3] - [pv[0], pv[2]]
            e = b - a
            g = c - a
            den = e[0] * g[1] - g[0] * e[1]
            if abs(den) < 1e-7:
                continue
            x0 = dx * 0.31 - a[0]
            y0 = dz * 0.31 - a[1]
            u = (x0 * g[1] - y0 * g[0]) / den
            v = (y0 * e[0] - x0 * e[1]) / den
            z = tri[0, 0] + (tri[1, 0] - tri[0, 0]) * u + (tri[2, 0] - tri[0, 0]) * v
            accept = (u >= 0) & (v >= 0) & (u + v <= 1) & (z > depth) & (radius <= 1)
            if not accept.any():
                continue
            a, b, c = tri[:, 3:5]
            uv = a + u[accept, None] * (b - a) + v[accept, None] * (c - a)
            tc = (uv * [w, h]).astype(int) % [w, h]
            brightness = 0.5 + 0.5 * abs(tri[:, 5].mean())
            im[accept, :3] = np.clip((img[tc[:, 1], tc[:, 0], :3] * 1.13 + 9) * brightness, 0, 255)
            depth[accept] = z[accept]
    # Tire sidewall uses a constant texel on the dark shoulder.
    return image(im)


def wheel_mesh(pivot, side, rad, half):
    pos = []
    uv = []

    def point(k):
        a = k * (np.pi / 6)
        return np.array([np.cos(a), np.sin(a)])

    for j in range(12):
        v = point(j)
        w = point(j + 1)
        for t in (np.zeros(2), v, w):
            pos.append([half * side, t[0] * rad, t[1] * rad])
            uv.append([0.5 + 0.475 * t[0], 0.5 - 0.475 * t[1]])
        for y, t in [(1, v), (-1, v), (1, w), (-1, v), (-1, w), (1, w)]:
            pos.append([half * side * y, t[0] * rad, t[1] * rad])
            uv.append([0.96, 0.5])
    return packed(np.array(pos) + pivot, np.array(uv), 238, 255)


flame = np.zeros((64, 64, 4), dtype="u1")
hotness = np.exp(-(xx**2) * 5 - yy**2 * 4)
flame[:, :, :3] = np.clip([19, 91, 255] + hotness[:, :, None] * [205, 160, 0], 0, 255)
flame[:, :, 3] = np.uint8(hotness * 235)
plume = image(flame, True)
models = []
for id in range(len(list(Path(".").glob("model*.raw")))):
    if id == racers:
        # A colored core keeps tail lamps red even on the white parcel van.
        # The shoulder uses alpha falloff instead of clipping additive RGB.
        caplight = np.zeros((32, 32, 4), dtype="u1")
        sy, sx = np.mgrid[-1:1:32j, -1:1:32j]
        caplight[:, :, :3] = [255, 27, 8]
        caplight[:, :, 3] = np.clip((1 - (sx**2 + sy**2)) * 1.9, 0, 1) ** 2 * 255
        running = image(caplight, True)
    ts, parts = readmodel(id)
    buckets = collections.defaultdict(list)
    piv = np.zeros((4, 3), dtype="<f4")
    low = np.concatenate([x[:, :3] for s, c, t, m, k, p, x in parts])
    size = np.max(abs(low), 0)
    buckets[(2, shade, 0, 9)].append(
        packed(quad(size[0] * 1.27, size[1] * 1.18, low[:, 2].min() + 0.062), card(), 255, 225)
    )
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
        cap = 128 if id < racers else 64
        trafficPaint = id >= racers and slot == 5 and w == h == 128 and not blend
        if trafficPaint:
            cap = 128
            coat = 1
            # The traffic source combines badges, grille and bodywork. Keep the
            # response low and avoid specular highlights below the rocker panels.
            alpha = np.clip(26 + 22 * np.exp(-(((nz - 0.24) / 0.33) ** 2)), 0, 48) * np.clip(
                pos[:, 2] * 4 + 0.16, 0, 1
            )
            col = np.clip(
                (0.78 + 0.185 * nz + 0.058 * nx - 0.04 * ny)[:, None] * [251, 252, 255], 75, 255
            )
            img[:, :, :3] = np.clip(img[:, :, :3].astype(float) * 1.065 + 3, 0, 255)
        elif id >= racers and slot == 5 and blend:
            # All six use a black windshield mask. Keep the trim dark, with a
            # restrained blue reflection at the top of the glass.
            coat = 7
            img[:, :, :3] = [9, 18, 27]
            img[:, :, 3] = np.minimum(img[:, :, 3], 242)
            col[:] = 255
        elif slot in (16, 17):
            piv[c] = [-pv[1], pv[0], pv[2]]
            if id < racers:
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
                        (0.58 + 0.22 * nz + 0.08 * np.abs(nx))[:, None] * [223, 230, 248], 0, 255
                    )
                if key == 0x22719FA9:
                    col = np.clip(
                        (0.34 + 0.62 * np.abs(nx) + 0.23 * nz)[:, None] * [245, 248, 255], 0, 255
                    )
                    img[:, :, :3] = np.clip(img[:, :, :3].astype(int) * 1.12 + 8, 0, 255)
                    coat = 5
        elif w >= 512:
            cap = 512 if id == 0 else 256
            coat = 1
            # Gloss strength is independent of the base paint. Leave the underbody dark.
            alpha = np.clip(73 + 39 * np.exp(-(((nz - 0.29) / 0.29) ** 2)) + 17 * nz, 0, 134) * np.clip(
                0.85 + nz * 2.2, 0.06, 1
            )
            col = np.clip(
                (0.65 + 0.30 * nz + 0.085 * nx - 0.072 * ny)[:, None] * [255, 251, 249], 59, 255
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
            col[:] = np.clip((pos[:, 2:3] - 0.28) * 0.99 + 0.25, 0.3, 1) * [242, 250, 255]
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
        buckets[(b, idx, bone, coat)].append(packed(pos, x[:, 3:5], col, alpha, gloss))
    if id >= racers:
        # Group front/rear by direction, then by actual side. Both rear
        # lamps of the SUV carry the same group number in the source.
        anchors = collections.defaultdict(list)
        for line in Path(f"markers{id}.txt").read_text("ascii").splitlines():
            if not line.startswith("lamp "):
                continue
            _, g, fwd, left, up, *rest = line.split()
            if int(g) > 3:
                continue
            anchors[int(g) < 2, float(left) > 0].append([-float(left), float(fwd), float(up)])
        assert len(anchors) == 4
        for (front, left), a0 in anchors.items():
            center = np.mean(a0, 0)
            sign = 1 if front else -1
            shell = low[(abs(low[:, 0] - center[0]) < 0.26) & (abs(low[:, 2] - center[2]) < 0.27)]
            # Account for recessed lenses without moving the flare beyond the bumper.
            peak = max(center[1] * sign, max(sign * shell[:, 1], default=0))
            center[1] = sign * (min(peak, sign * center[1] + 0.125) + 0.035)
            q = quad(0.42 if front else 0.165, 0.26 if front else 0.128, 0)[:, [0, 2, 1]].copy()
            q += center
            buckets[(3 if front else 2, head if front else running, 0, 4 if front else 3)].append(
                packed(q, card(), 255, 255)
            )
    if id < racers:
        centers = {}
        for line in Path(f"markers{id}.txt").read_text("ascii").splitlines():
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
                [x[:, :3] for slot, c, t, m, k, p, x in parts if slot == (13 if ishead else 14)]
            )
            near = lens[(abs(lens[:, 0] - center[0]) < 0.18) & (abs(lens[:, 2] - center[2]) < 0.115)]
            if len(near):
                center[1] = front * (np.max(front * near[:, 1]) + 0.035)
            q = quad(0.48 if ishead else 0.37, 0.296 if ishead else 0.211, 0)[:, [0, 2, 1]].copy()
            q += center
            mode = 4 if ishead else 3
            buckets[(3, head if ishead else rear, 0, mode)].append(
                packed(q, card(), 255, 242 if ishead else 195)
            )
    if 0 < id < racers:
        tiretex = wheel_lod(parts, ts)
        for side in range(4):
            # Bound the rolling tire, never the square lighting card behind it.
            pts = np.concatenate(
                [
                    x[:, :3]
                    for slot, c, t, m, k, pv, x in parts
                    if slot == 17 and c == side and k == 0x78743CA1
                ]
            )
            rad = np.hypot(pts[:, 1] - piv[side, 1], pts[:, 2] - piv[side, 2]).max()
            width = (pts[:, 0].max() - pts[:, 0].min()) * 0.5
            buckets[(1, tiretex, 1 + side, 8)].append(
                wheel_mesh(piv[side], np.sign(piv[side, 0]), rad, width)
            )
    if id == 0:
        pipe = np.concatenate([x[:, :3] for slot, c, t, m, k, pv, x in parts if slot == 15])
        tip = pipe[pipe[:, 1] < pipe[:, 1].min() + 0.022]
        center = (tip.max(0) + tip.min(0)) * 0.5
        for variant, length in enumerate([0.90, 1.22]):
            for direction in [0, 1]:
                q = quad(0.112, length / 2, 0)
                q[:, 0] *= np.where(q[:, 1] > 0, 0.62, 1.05)
                if direction:
                    q = q[:, [2, 1, 0]]
                q += center + [0, -length * 0.42, 0]
                buckets[(3, plume, 0, 10 + variant)].append(packed(q, card(), 255, 234))
            q = quad(0.149, 0.149, 0)[:, [0, 2, 1]].copy() + center + [0, -0.045, 0]
            buckets[(3, plume, 0, 10 + variant)].append(packed(q, card(), 255, 238))
    draws = []
    blocks = []
    count = 0
    for b, t, bone, coat in sorted(buckets, key=lambda a: (a[3] != 9, a[0], a[2], a[1])):
        packed_part = np.concatenate(buckets[b, t, bone, coat])
        draws.append((count, len(packed_part), b * 1024 + t, bone + 16 * coat))
        blocks.append(packed_part)
        count += len(packed_part)
    raw = np.concatenate(blocks)
    vv, ii = np.unique(raw.view("V20"), return_inverse=True)
    assert len(vv) < 65535 and vv[ii].tobytes() == raw.tobytes()
    models.append(
        struct.pack("<3I", len(vv), count, len(draws))
        + piv.tobytes()
        + np.array(draws, "<u4").tobytes()
        + vv.tobytes()
        + ii.astype("<u2").tobytes()
    )
    print(id, len(vv), count // 3, len(draws))
# Single solid texel shared by prelit distant traffic.
assert image(np.full((8, 8, 4), 255, dtype="u1")) == len(textures) - 1
print("textures", len(textures), sum(map(len, textures)), "models", sum(map(len, models)))
Path("romfs/cars.bin").write_bytes(
    struct.pack("<II", 0x3144464E, len(textures)) + b"".join(textures + models)
)
