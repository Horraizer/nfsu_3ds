"""Recover original lamp images and pair off/on textures for the 3DS."""

import hashlib
import json
import re
import struct
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
from model import readmodel, tile


def read(p, at, n=1):
    return struct.unpack_from(f"<{n}I", p, at)


def head(p):
    magic, count = read(p, 0, 2)
    assert magic == 0x3144464E and 0 < count <= 512
    at = 8
    imgs = []
    for i in range(count):
        w, h, _fmt = read(p, at, 3)
        size = 12 + w * h * 2
        imgs.append(p[at : at + size])
        at += size
    return imgs, at


def mesh(p, at):
    v, ni, n = read(p, at, 3)
    return list(
        range(at + 60, at + 60 + n * 16, 16)
    ), at + 60 + n * 16 + v * 20 + ni * 2


def variants(p):
    _imgs, at = head(p)
    batches, end = mesh(p, at)
    assert read(p, end)[0] == 0x33425244
    for pos in batches:
        _, _, t, b = read(p, pos, 4)
        slot, key = read(p, end + 12 + 8 * ((b >> 8) & 255), 2)
        yield pos, t, b, slot, key


def bh(s):
    v = -1
    for c in s:
        v = (v * 33 + ord(c)) & 0xFFFFFFFF
    return v


def kits(car):
    return {
        0: "KIT00",
        **{bh(car + f"_STYLE0{i}_BRAKELIGHT"): f"STYLE0{i}" for i in range(1, 5)},
    }


def maps(work, cars):
    bank = defaultdict(list)
    for car in cars:
        d = work / car / "lamps"
        images = {}
        for f in d.glob("*.rgba"):
            name, size, _ = f.name.split(".")
            w, h = map(int, size.split("x"))
            images[name] = np.fromfile(f, "u1").reshape(h, w, 4)
        for name, orig in sorted(images.items()):
            stem, side = name.rsplit("_", 1)
            if side == "ON":
                continue
            off = images.get(stem + "_OFF")
            lit = images.get(stem + "_ON")
            glass = "_GLASS" in stem
            sidepair = side in ("LEFT", "RIGHT") and not glass
            if (
                off is None
                or off.shape != orig.shape
                or (not sidepair and not np.array_equal(off, orig))
            ):
                lit = None
            if lit is not None and np.array_equal(orig, lit):
                lit = None
            for kind in ("plain", "red", "glass", "blend"):
                blend = kind in ("glass", "blend")
                if blend != glass:
                    continue
                a = orig.copy()
                if kind == "red":
                    a[:, :, :3] = np.maximum(a[:, :, :3], [148, 9, 6])
                if kind == "glass":
                    a[:, :, 3] = np.minimum(a[:, :, 3], 68)
                for cap in [128]:
                    old = tile(a, cap, blend)
                    row = (car, name, kind, cap, orig, lit)
                    if not any(x[:3] == row[:3] for x in bank[old]):
                        bank[old].append(row)
    return bank


def originals(work, cars):
    out = defaultdict(list)
    for car in cars:
        d = work / car
        for path in [d / "0_0.raw", *d.glob("14_*.raw")]:
            ts, parts = readmodel(path)
            kit = kits(car)[
                int(path.stem.split("_")[1]) if path.name.startswith("14_") else 0
            ]
            for slot, c, t, m, k, pv, x in parts:
                if slot != 14 or t >= len(ts):
                    continue
                w, h, _fmt, _test, blend, raw = ts[t]
                if w >= 512 or not w * h:
                    continue
                img = np.frombuffer(raw, "u1", w * h * 4).reshape(h, w, 4)
                a = img.copy()
                if blend:
                    a[:, :, 3] = np.minimum(a[:, :, 3], 68)
                else:
                    a[:, :, :3] = np.maximum(a[:, :, :3], [148, 9, 6])
                out[tile(a, 128, bool(blend))].append((car, kit, hex(k), img))
    return out


def writeword(p, pos, x):
    struct.pack_into("<I", p, pos, x)


def tilepair(row):
    car, name, kind, cap, im, on = row
    blend = kind in ("glass", "blend")

    def single(img):
        img = img.copy()
        if kind == "glass":
            img[:, :, 3] = np.minimum(img[:, :, 3], 68)
        return tile(img, cap, blend)

    # Recover the emitting region before quantization. Dark surrounds, glass,
    # highlights and halos remain on their original materials.
    if (
        car == "FOCUS"
        and name.startswith(("STYLE01_", "STYLE03_"))
        and on is not None
        and not blend
    ):
        old = im.astype(np.int16)
        lit = on.astype(np.int16)
        mask = (
            (lit[:, :, 0] > 72)
            & (lit[:, :, 0] > lit[:, :, 1] * 1.6)
            & (lit[:, :, 0] > lit[:, :, 2] * 1.5)
        )
        mask &= (np.max(abs(lit - old), axis=2) > 8) | (lit[:, :, 0] > 155)
        im = im.copy()
        on = on.copy()
        if name.startswith("STYLE03_"):
            # Keep the black bezel outside the small apertures dark.
            mask = (lit[:, :, 0] > 42) & (lit[:, :, 0] > lit[:, :, 1] * 1.25)
            im[mask, 0] = np.minimum(old[mask, 0], 82)
        else:
            im[mask, 0] = np.minimum(old[mask, 0], 155)
        on[mask, 0] = np.clip(lit[mask, 0] + 95, 205, 255)
        on[mask, 1:3] = np.maximum(
            np.maximum(lit[mask, 1:3], old[mask, 1:3]),
            [102, 60] if name.startswith("STYLE03_") else [48, 34],
        )
    cold = single(im)
    if on is None:
        return (cold,)
    hot = single(on)
    assert cold[:12] == hot[:12], (car, name, cold[:12], hot[:12])
    return (cold,) if cold == hot else (cold, hot)


def lookup(bank, extra, im, coat, car, kit):
    if coat not in (0, 2):
        return None
    opts = [
        x
        for x in bank.get(im, [])
        if (not car or x[0] == car) and (not kit or x[1].startswith(kit))
    ]
    if not opts:
        if coat != 2:
            return None
        restore = {
            tile(a, 128, False)
            for c, k, key, a in extra[im]
            if (not car or c == car) and (not kit or k == kit)
        }
        assert len(restore) == 1, (car, kit, len(restore))
        return (restore.pop(),)
    pairs = {tilepair(x) for x in opts}
    assert len(pairs) == 1, (car, kit, [x[:4] for x in opts])
    result = pairs.pop()
    if coat == 0 and len(result) == 1:
        return None
    return result


def player(f, bank, extra, covers):
    car = f.parent.name
    original = f.read_bytes()
    imgs, a = head(original)
    _draws, end = mesh(original, a)
    skin = read(original, end + 8)[0]
    work = bytearray(original)
    out = []
    tex = {}
    refs = defaultdict(dict)
    styles = Counter()
    for j, t, b, s, key in variants(original):
        coat = b // 16 % 16
        kit = kits(car)[key] if s == 14 else None
        idx = t % 1024
        pack = None
        if car == "RX7" and coat == 3:
            # The original release dims the two stock flare sprites on this car.
            v, _ni, n = read(original, a, 3)
            first, count = read(original, j, 2)
            vertices = a + 60 + 16 * n
            assert count == 12
            for index in struct.unpack_from(
                f"<{count}H", original, vertices + 20 * v + 2 * first
            ):
                work[vertices + 20 * index + 19] = 66
        if s == 14 and car == "RX7" and not key and coat == 2:
            pack = tilepair(
                next(
                    x
                    for options in bank.values()
                    for x in options
                    if x[:4] == ("RX7", "KIT00_OFF", "red", 128)
                )
            )
        elif s == 14 or (s in (6, 11) and not key):
            pack = lookup(bank, extra, imgs[idx], coat, car, kit or "KIT00")
        if pack:
            assert imgs[idx][:12] == pack[0][:12]
            if len(pack) == 2:
                styles[kit or "other"] += 1
            # A lens on a wing is not part of the painted surface.
            b = (b & 0xFF0F) | (
                96 if len(pack) == 2 else 32 if imgs[idx] in covers else 0
            )
            writeword(work, j + 12, b)
        else:
            assert coat != 2
            pack = (imgs[idx],)
        refs[idx].setdefault(pack, []).append((j, t))
    # Preserve implicit paint[0] sky, trailing white tile and unused accessories.
    for idx, im in enumerate(imgs):
        if idx not in refs:
            out.append(im)
        for pack, items in refs[idx].items():
            tex[idx, pack] = len(out)
            for j, t in items:
                writeword(work, j + 8, t - idx + len(out))
            out.extend(pack)
    assert imgs[0] == out[0] and imgs[-1] == out[-1]
    assert all(styles[k] for k in kits(car).values()), (car, styles)
    writeword(work, end + 8, tex[skin, (imgs[skin],)])
    assert len(out) <= 512
    payload = original[:4] + struct.pack("<I", len(out)) + b"".join(out) + work[a:]
    f.write_bytes(payload)


def generate(root, work, romfs, cars, edition=None):
    bank = maps(work, cars)
    extra = originals(work, cars)
    # Some clear shells were exported as fully opaque diffuse material.
    # Recognize the actual cover artwork rather than using its size or car.
    covers = set()
    for im, records in extra.items():
        if im in bank or read(im, 0, 3)[2]:
            continue
        for car, kit, key, img in records:
            if any(
                f.read_bytes() == img.tobytes()
                for f in (work / car / "lamps").glob(kit + "_GLASS_*.rgba")
            ):
                covers.add(im)
    if not edition:
        assert len(covers) == 2
    for car in cars:
        player(romfs / "shop" / car / "cars.bin", bank, extra, covers)
    write_lamps(root, work, romfs, bank, edition)


def grid_reference(offset, img, kind, pair):
    normal, red = img.copy(), img.copy()
    red[:, :, :3] = np.maximum(red[:, :, :3], [148, 9, 6])
    if kind == "glass":
        normal[:, :, 3] = np.minimum(normal[:, :, 3], 68)
    width, height, alpha = read(pair[0], 0, 3)
    return dict(offset=offset, w=width, h=height, count=len(pair), rgba=alpha, hashes={
        "0": hashlib.sha256(tile(normal, 128, kind == "glass")).hexdigest(),
        "2": hashlib.sha256(tile(red, 128, False)).hexdigest(),
    })


def write_lamps(root, work, romfs, bank, edition):
    # lamps.txt gives the original material names in first-use order, so this
    # standalone pass never needs generated race grids or their archive.
    table = {}
    for row in bank.values():
        for entry in row:
            table[entry[:3]] = entry
    index = {}
    for line in (root / "lamp39.inc").read_text("ascii").splitlines():
        match = re.match(r"^\{(\d+),\d+,(\d+),(\d+),\d+,\d+,(\d+),([01]),", line)
        if match:
            pos, w, h, n, fmt = map(int, match.groups())
            value = (w, h, n, fmt)
            assert index.setdefault(pos, value) == value
    material = Path(__file__).with_name("lamps.txt").read_text("ascii").splitlines()
    references = {}
    integra = None
    with (romfs / "lamp39.bin").open("wb") as out:
        for line, (pos, (w, h, n, fmt)) in zip(
            material, sorted(index.items()), strict=True
        ):
            car, name, kind = line.split()
            if kind == "opaque":
                # This glass material is used as a diffuse cover on the grid.
                img = table[car, name, "glass"][4]
                pair = (tile(img, 128, False),)
            else:
                pair = tilepair(table[car, name, kind])
            if edition:
                # Grid paint indices depend on decoded source data and texture
                # deduplication. Match the actual tiled image on each actor.
                if kind != "opaque":
                    img = table[car, name, kind][4]
                references[pos] = grid_reference(out.tell(), img, kind, pair)
                if (car, name, kind) == ("INTEGRA", "KIT00_OFF", "plain"):
                    integra = references[pos]
            else:
                assert (
                    out.tell() == pos
                    and len(pair) == n
                    and all(read(x, 0, 3) == (w, h, fmt) for x in pair)
                )
            out.write(b"".join(pair))
        if edition == "gc":
            # Some GameCube rivals wear the STYLE03 lenses instead of the
            # stock Integra pair. Keep both and bind by the actual grid image.
            extra = table["INTEGRA", "STYLE03_OFF", "plain"]
            pair = tilepair(extra)
            if integra is None or len(pair) != 2:
                raise ValueError("Incomplete GameCube Integra lamp pair")
            integra["alternate"] = grid_reference(out.tell(), extra[4], "plain", pair)
            out.write(b"".join(pair))
    if edition:
        (work / "lamp39.json").write_text(json.dumps(references), encoding="ascii")
