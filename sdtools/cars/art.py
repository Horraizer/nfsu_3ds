"""Shop badges, paint deltas and the manufacturer texture atlas."""

import re
import struct
import subprocess
import sys
from pathlib import Path

import model
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT))
import badges46


def manufacturers(raw, dest):
    mapped = {}
    with raw.open("rb") as f:
        while header := f.read(12):
            key, w, h = struct.unpack("<III", header)
            assert h == 64 and w in (64, 128)
            pixels = (
                np.fromfile(f, "u1", w * h * 4).reshape(32, 2, w // 2, 2, 4).astype("f")
            )
            alpha = pixels[:, :, :, :, 3:]
            rgb = (pixels[:, :, :, :, :3] * alpha).sum((1, 3)) / np.maximum(
                1, alpha.sum((1, 3))
            )
            icon = (
                np.concatenate([rgb, alpha.mean((1, 3))], axis=2).round().astype("u1")
            )
            cell = np.zeros((32, 64, 4), "u1")
            left = (64 - w // 2) // 2
            cell[:, left : left + w // 2] = icon
            mapped[key] = cell
    assert len(mapped) == 13
    atlas = np.zeros((128, 256, 4), "u1")
    for n, key in enumerate(sorted(mapped)):
        x = n % 4 * 64
        y = n // 4 * 32
        atlas[y : y + 32, x : x + 64] = mapped[key]
    dest.write_bytes(
        struct.pack("<I", len(mapped))
        + np.array(sorted(mapped), "<u4").tobytes()
        + model.tile(atlas, 512, True)[12:]
    )


def vinyls(raw, shop, keys):
    textures, _ = model.readmodel(raw / "0_0.raw")
    rgba = next(t[-1] for t in textures if t[:2] == (512, 512))

    def skin(pixels):
        data = model.tile(np.frombuffer(pixels, "u1").reshape(512, 512, 4), 512, False)
        return np.frombuffer(data, "<u2", offset=12)

    base = skin(rgba)
    for k in keys:
        alt = skin((raw / f"31_{k}.rgba").read_bytes())
        delta = np.flatnonzero(base != alt)
        assert len(delta)
        packed = (
            np.column_stack([delta & 65535, delta >> 16, alt[delta]])
            .astype("<u2")
            .tobytes()
        )
        name = "vinyl.bin" if k == 3417793767 else f"v{k}.bin"
        (shop / name).write_bytes(struct.pack("<II", k, len(delta)) + packed)


def legacy_badges(path, dest, brands):
    # The original shop uses the same sponsor art as marks46, excluding the
    # hood and the extended sponsor set. Rebuild it from those raw PC panels.
    logos, panels = badges46.panels(path)
    table = []
    payload = bytearray()
    known = {}

    def put(data):
        if data not in known:
            known[data] = len(payload)
            payload.extend(data)
        return known[data]

    images = {
        (brand, wide): badges46.tile(t)
        for brand in brands
        for wide, (_, t) in enumerate(logos[brand])
    }
    for (slot, layout), body in sorted(badges46.stickers(panels).items()):
        if slot < 67:
            continue
        for brand in brands:
            tex = images[brand, slot in (67, 75)]
            table.append([slot, layout, brand, len(body) // 20, put(body), put(tex)])
    assert len(table) == 440
    dest.write_bytes(
        struct.pack("<III", 0x36434544, len(table), len(payload))
        + np.asarray(table, "<u4").tobytes()
        + payload
    )


def gamecube_images(raw):
    # GC uses half-size sponsor artwork and opaque brake maps. Expand texels
    # before the usual 128-pixel cap. The transparent brake overlays must
    # still match the stock texture in this edition's own packed car.
    def image(texture, expand):
        width, height, test, blend, pixels = texture
        if expand:
            rgba = np.frombuffer(pixels, "u1").reshape(height, width, 4)
            pixels = rgba.repeat(2, axis=0).repeat(2, axis=1).tobytes()
            width *= 2
            height *= 2
        return struct.pack("<4I", width, height, test, blend) + pixels

    # Only the marks exporter's private intermediate files are rewritten.
    brands, panels = badges46.panels(raw)
    out = bytearray(struct.pack("<I", len(brands)))
    for key, variants in brands.items():
        out.extend(struct.pack("<I", key))
        for token, texture in variants:
            out.extend(struct.pack("<I", token))
            out.extend(image(texture, True))
    for slot, layout, data in panels:
        out.extend(struct.pack("<3I", slot, layout, len(data) // 32))
        out.extend(data)
    raw.write_bytes(out)
    brake = raw.with_suffix(".brake")
    out = bytearray()
    for level, wheel, material, texture, data in badges46.brakes(brake):
        out.extend(struct.pack("<4I", level, wheel, material, texture is None))
        if texture is not None:
            out.extend(image(texture, not texture[3]))
        out.extend(struct.pack("<I", len(data) // 32))
        out.extend(data)
    brake.write_bytes(out)


def decals(raw, work, romfs, cars, edition=None):
    fitment = (ROOT / "fitment.h").read_text("ascii")
    brands = re.findall(r"brands\[\]=\{([^}]+)\}", fitment)
    assert len(set(brands)) == 1
    keys = sorted(int(k) for k in re.findall(r"(\d+)u", brands[0]))
    assert len(keys) == 22
    for car in cars:
        if edition == "gc":
            gamecube_images(raw / (car + ".raw"))
        legacy_badges(raw / (car + ".raw"), romfs / "shop" / car / "badges.bin", keys)
    subprocess.run(
        [sys.executable, "-B", ROOT / "badges46.py", raw, romfs / "shop"],
        cwd=work,
        check=True,
    )
    generated, source = work / "marks46.inc", ROOT / "marks46.inc"
    if edition:
        import editions
        if editions.marks(generated, work / "extras46/marks") != editions.marks(source):
            raise ValueError("Unexpected sponsor image or panel layout")
    elif generated.read_text("ascii") != source.read_text("ascii"):
        raise ValueError("Unexpected PC marks layout")
    (work / "extras46/marks").rename(romfs / "marks")
