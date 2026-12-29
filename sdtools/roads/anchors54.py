"""Generate road-local links between collision actors and their own 3DS meshes."""

from collections import defaultdict
import math
import struct
import subprocess


HEADER = struct.Struct("<4sII")
DIRECTORY = struct.Struct("<8I")
ROW = struct.Struct("<4H2I")
STREAM = struct.Struct("<4H3I4H2iI")
AREA = struct.Struct("<4H")
POINT = struct.Struct("<2f")
EXTRA = struct.Struct("<6I")
FORMATS = (ROW, STREAM, AREA, POINT, EXTRA)
ID = {"ps": 1, "gc": 2, "xb": 3}
ALT = 0xF000
EXTRA_SLOT = 0xFF00
# Other roads in the same installation carry these sections permanently.
# Require the exact model, pose, mesh transform and centre of mass as well.
SOURCES = {
    (2, 1105): 12, (2, 703): 1106, (8, 601): 62, (12, 601): 62,
    (1105, 1301): 1106, (1106, 1105): 12, (1008, 1004): 12,
    (1008, 1206): 12, (1107, 703): 1106, (1109, 601): 62,
}


def require(condition, message):
    if not condition:
        raise ValueError("3DS prop geometry: " + message)


def checksum(data):
    h = 2166136261
    for byte in data:
        h = ((h ^ byte) * 16777619) & 0xffffffff
    return h


def validate(path, edition):
    """Check a console directory without loading any converter dependencies."""
    require(HEADER.size <= path.stat().st_size <= 1048576, "file size")
    raw = path.read_bytes()
    tag, code, count = HEADER.unpack_from(raw)
    offset = HEADER.size + count * DIRECTORY.size
    require(tag == b"PR54" and code == ID[edition] and count == 30
            and offset <= len(raw), "header")
    last = 0
    permanent = set()
    streamed = set()
    totals = [0, 0]
    for entry in DIRECTORY.iter_unpack(raw[HEADER.size:offset]):
        road, start, rows, streams, areas, points, extras, digest = entry
        require(last < road <= 65535 and start == offset and rows <= 4096
                and streams <= 512 and areas <= 512 and points <= 8192
                and extras <= 32, "directory")
        last = road
        tables = []
        for n, fmt in zip(entry[2:7], FORMATS):
            end = offset + n * fmt.size
            require(end <= len(raw), "short table")
            tables.append(list(fmt.iter_unpack(raw[offset:end])))
            offset = end
        require(checksum(raw[start:offset]) == digest, "page checksum")
        fixed, donors, zones, polygon, images = tables
        require(fixed == sorted(fixed) and len({a[3] for a in fixed}) == rows,
                "duplicate or unsorted groups")
        for key, section, instance, group, model, _ in fixed:
            require(key == road and (group < 40960 or group >= ALT), "group ID")
            permanent.add((key, section, instance, model))
        covered = set()
        cursor = 0
        for key, section, first, n in zones:
            require(key == road and first == cursor and 3 <= n <= 16, "visibility polygon")
            covered.add(section)
            cursor += n
        require(cursor == points and all(math.isfinite(v) for xy in polygon for v in xy),
                "visibility points")
        require(covered == {a[1] for a in donors}, "section coverage")
        require([a[:3] for a in donors] == sorted(a[:3] for a in donors), "stream order")
        for key, section, instance, src, model, ib, vb, n, nv, span, tex, dx, dy, _ in donors:
            require(key == road and src == SOURCES.get((key, section))
                    and 0 < ib < 0x80000000 - n * 2 and 0 < vb < 0x80000000 - span * 16
                    and n > 0 and n % 3 == 0 and 0 < nv <= min(n, span)
                    and (tex < 1200 or EXTRA_SLOT <= tex < EXTRA_SLOT + extras)
                    and abs(dx) <= 65535 and abs(dy) <= 65535, "stream geometry")
            streamed.add((key, section, instance, model))
        require(sum(a[8] for a in donors) < 65535 and sum(a[7] for a in donors) <= 262144,
                "stream index buffer")
        for src, off, w, h, fmt, _ in images:
            require(src in SOURCES.values() and 0 < off < 0x80000000 - w * h * 2
                    and fmt <= 1 and all(8 <= v <= 256 and not v & (v - 1)
                                         for v in (w, h)), "stream texture")
        totals[0] += rows
        totals[1] += streams
    # The drift grids for these two tracks restore the same collision actor.
    # Each needs its own mesh link, even in an otherwise valid rebuilt map.
    for road in (1303, 1304):
        require((road, 701, 20, 423485682) in permanent, f"missing drift prop on {road}")
    require(offset == len(raw) and totals == [10442, 412] and len(permanent) == 4651
            and len(streamed) == 212 and permanent.isdisjoint(streamed), "incomplete map")


def read_survey(lines):
    origins = {}
    actors = {}
    groups = defaultdict(list)
    zones = defaultdict(list)
    for line in lines:
        tag, *fields = line.split()
        if tag == "R":
            road, x, y, unit = map(int, fields)
            require(road not in origins and unit > 0, "road origin")
            origins[road] = (x, y, unit)
        elif tag == "P":
            section, instance, model = map(int, fields[:3])
            key = road, section, instance
            identity = model, tuple(fields[3:])
            require(actors.setdefault(key, identity) == identity, "direction mismatch")
        elif tag == "G":
            section, instance, length, digest = map(int, fields)
            model = actors[road, section, instance][0]
            groups[road].append((section, instance, model, length, digest))
        elif tag == "Z":
            values = list(map(float.fromhex, fields[1:]))
            require(len(values) % 2 == 0, "polygon coordinates")
            zones[road, int(fields[0])].append(list(zip(values[::2], values[1::2])))
        else:
            raise ValueError("Unknown prop survey record")
    require(len(origins) == 30 and len(actors) == 4863, "collision actors")
    return origins, actors, groups, zones


def mesh(path):
    import numpy as np
    raw = path.read_bytes()
    sig, p, s, n, c, q, v, i = struct.unpack_from("<8I", raw)
    require(sig == 0x324c5351 and 0 < n <= 40960, "world header")
    off = 32 + 16 * p + 12 * s
    desc = np.frombuffer(raw, "<u4", 8 * n, off).reshape(-1, 8)
    vo = off + 32 * n + 4 * (c + q)
    io = vo + 16 * v
    vertices = np.frombuffer(raw, "<u2", 8 * v, vo).reshape(-1, 8)
    indices = np.frombuffer(raw, "<u2", i, io)
    nt, = struct.unpack_from("<I", raw, io + 2 * i)
    require(0 < nt <= 1200, "texture count")
    pos = io + 2 * i + 4
    images = []
    for _ in range(nt):
        w, h, fmt = struct.unpack_from("<3I", raw, pos)
        pos += 12
        end = pos + w * h * 2
        require(end <= len(raw), "short texture")
        images.append((pos, w, h, fmt, raw[pos:end]))
        pos = end
    return desc, vertices, indices, images, vo, io, raw


def positions(desc, vertices, indices, lengths, table, base=0):
    import numpy as np
    # Compare triangle-ordered positions, independent of deduplication,
    # texture order, visibility sequences and per-bank vertex numbering.
    for length in lengths:
        ids = np.flatnonzero(desc[:, 1] == length)
        if not len(ids):
            continue
        offsets = desc[ids, 0, None] + np.arange(length)
        points = vertices[desc[ids, 3, None] + indices[offsets], :3]
        hashes = np.full(len(ids), 2166136261, dtype=np.uint32)
        for component in points.reshape(len(ids), -1).T:
            hashes ^= component
            hashes *= 16777619
        for digest, index in zip(hashes, ids):
            table[length, int(digest)].append(base + int(index))


def uv_groups(path):
    data = path.read_bytes()
    n, tag = struct.unpack_from("<I4s", data, len(data) - 8)
    require(tag == b"UV54" and n <= 128, "UV directory")
    return {key: {struct.unpack_from("<I", data, pos + 16 * j)[0] for j in range(count)}
            for key, pos, count, _, _ in struct.iter_unpack("<5I", data[-8-20*n:-8])}


def fixed_groups(road, records, path, romfs, patched):
    import numpy as np
    desc, vertices, indices, *_ = mesh(path)
    lengths = {row[3] for row in records}
    table = defaultdict(list)
    positions(desc, vertices, indices, lengths, table)
    blocked = set(patched)
    direction = romfs / "dir31" / f"{road}.bin"
    if direction.is_file():
        data = direction.read_bytes()
        sig, key, _, k, parts, _, nv, ni = struct.unpack_from("<8I", data)
        require(sig == 0x31335244 and key == road and parts <= 4096, "direction header")
        blocked.update(struct.unpack_from(f"<{k}H", data, 32))
        groups = np.frombuffer(data, "<u4", 8 * parts, 32 + 2 * k).reshape(-1, 8).copy()
        groups[:, 3] = 0  # One vertex bank. The stored value is the material pass.
        points = np.frombuffer(data, "<u2", 8 * nv, len(data) - 16 * nv - 2 * ni)
        elements = np.frombuffer(data, "<u2", ni, len(data) - 2 * ni)
        positions(groups, points.reshape(-1, 8), elements, lengths, table, ALT)
    paving = ((romfs if road == 1 else path.parent) / "paving.bin").read_bytes()
    sig, count = struct.unpack_from("<2I", paving)
    require(sig == 0x31564150, "paving header")
    blocked.update(struct.unpack_from(f"<{count}I", paving, 12))
    matches = []
    for section, instance, model, n, digest in records:
        ids = table[n, digest]
        require(len(ids) == 1 and ids[0] not in blocked,
                f"unmatched or ambiguous road {road} section {section} instance {instance}")
        matches.append((road, section, instance, ids[0], model, digest))
    if road == 1:
        # An independently submitted slice must never leave a static copy.
        data = (romfs / "sight.bin").read_bytes()
        sig, _, groups, _, count = struct.unpack_from("<5I", data)
        require(sig == 0x33534956 and groups == len(desc), "Olympic visibility")
        extra = np.frombuffer(data, "<u4", 8 * count, 20).reshape(-1, 8)
        for _, _, _, j, _, _ in matches:
            if j < ALT:
                a, n = map(int, desc[j, :2])
                require(not np.any((extra[:, 0] < a + n) & (extra[:, 0] + extra[:, 1] > a)),
                        "overlapping Olympic slice")
    return sorted(matches)


def stream_groups(road, missing, origins, zones, actors, links, source):
    import numpy as np
    streams, areas, points, extras = [], [], [], []
    if not missing:
        return streams, areas, points, extras
    x, y, unit = origins[road]
    textures = {t[1:]: j for j, t in enumerate(mesh(source(road))[3])}
    for section in sorted({k[1] for k in missing}):
        for poly in zones[road, section]:
            areas.append((road, section, len(points), len(poly)))
            points.extend(poly)

    current = None
    for key in sorted(missing):
        _, section, instance = key
        src = SOURCES[road, section]
        if src != current:
            desc, vertices, indices, images, vo, io, raw = mesh(source(src))
            current = src
        candidates = [k for k in links if k[0] == src and actors[k] == actors[key]]
        require(len(candidates) == 1, f"no unique placement for {key}")
        sx, sy, scale = origins[src]
        require(unit == scale == 16, "stream coordinate units")
        dx, dy = (sx - x) * unit, (sy - y) * unit
        for _, _, _, j, model, _ in links[candidates[0]]:
            require(j < ALT, "alternate stream source")
            a, n, tex, bank = map(int, desc[j, :4])
            require(tex < len(images), "non-opaque stream source")
            offset, w, h, fmt, pixels = images[tex]
            material = w, h, fmt, pixels
            if material not in textures:
                textures[material] = EXTRA_SLOT + len(extras)
                extras.append((src, offset, w, h, fmt, checksum(pixels)))
            ids = indices[a:a+n].astype(int)
            low = int(ids.min())
            span = int(ids.max()) - low + 1
            coords = vertices[ids + bank].view("<i2")
            require(np.all(coords[:, 3] == 1) and
                    np.all(np.abs(coords[:, :2].astype(int) + [dx, dy]) <= 32767),
                    "stream position overflow")
            ib = io + 2 * a
            vb = vo + 16 * (bank + low)
            payload = raw[ib:ib+2*n] + raw[vb:vb+16*span]
            streams.append((road, section, instance, src, model, ib, vb, n,
                            len(set(ids)), span, textures[material], dx, dy, checksum(payload)))
    return streams, areas, points, extras


def encode(lines, scratch, romfs, square, edition):
    origins, actors, groups, zones = read_survey(lines)
    patched = uv_groups(romfs / "uv33.bin")

    def source(road):
        return square if road == 1 else scratch / "data" / str(30 if road == 3 else road) / "square.bin"

    pages = {}
    links = defaultdict(list)
    for road in sorted(origins):
        fixed = fixed_groups(road, groups[road], source(road), romfs, patched.get(road, ()))
        pages[road] = fixed
        for row in fixed:
            links[row[:3]].append(row)

    missing = actors.keys() - links.keys()
    header = bytearray(HEADER.pack(b"PR54", ID[edition], len(pages)))
    offset = HEADER.size + len(pages) * DIRECTORY.size
    body = bytearray()
    for road, fixed in pages.items():
        gaps = [key for key in missing if key[0] == road]
        tables = (fixed, *stream_groups(road, gaps, origins, zones, actors, links, source))
        data = b"".join(fmt.pack(*row) for fmt, table in zip(FORMATS, tables) for row in table)
        header += DIRECTORY.pack(road, offset + len(body), *map(len, tables), checksum(data))
        body += data
    return header + body


def build(pc, scratch, romfs, square, edition):
    from host import compile_host
    executable = compile_host(scratch, "anchors54")
    lines = subprocess.check_output([executable, pc]).decode("ascii").splitlines()
    pending = scratch / "props54.bin"
    pending.write_bytes(encode(lines, scratch, romfs, square, edition))
    validate(pending, edition)
    pending.replace(romfs / "props54.bin")
