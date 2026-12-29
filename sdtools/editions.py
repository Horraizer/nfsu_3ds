"""Normalized console bank identities shared by the offline 3DS tools."""
import hashlib
from pathlib import Path
import re
import stat
import struct

ID = {"ps": 1, "gc": 2, "xb": 3}

# Console-only products have no equivalent in the PC release catalog.
EXTRA_OUTPUTS = {"romfs/props54.bin": "roads"}

# GLOBALB, INGAMEB, ordered engine banks and MU_Pause.fng in INGAMEB.
# No data or offsets from another edition are used as a fallback.
BANKS = {
    "ps": (
        "c21b329a28769429ea902e1701e457bf41b5c254ffd04b24504f6f939c183766",
        "28643c6cf9b7b4a1db7eb757daf454a75c3a4e8dde952318e9b003dfd312818c",
        "0fd929293697b8a6d23c0f452adf44314a73b5645f226d3c9c79e3e65931ef52",
        0xe858c,
    ),
    "gc": (
        "511dcc2d6d751f313a3a82fceb6f21edc5e686fd0ce75e0c085c8b1b953ea6e5",
        "bbe047fe93ad07ad3f75cc0bde202b48d2dd76cc77b5ba9565ccf859f9c9e9b6",
        "22ab18e1c9fc29a6ccfecc6a50cf44e19845676c9d6e7fdc820f2d9b5f959cbb",
        0xae28c,
    ),
    "xb": (
        "8d10ec79c7620fecc0113112e9bce5c3606fa062edb4766faf7e905fe63b78a2",
        "997cf465ebac26a2f801b827c895c27581b5fb24d578c5b5e64c52d551909ea7",
        "be26afe933c69ae99a68cf2915d2b646772195830013194be242a2d096c48b9d",
        0x1b718c,
    ),
}


def normalized(edition):
    """Identities of normalized inputs, in PS2, GameCube, Xbox order."""
    start = ID[edition] * 2 - 1
    result = {}
    for line in Path(__file__).with_name("normalized.tsv").read_text("ascii").splitlines():
        fields = line.split("\t")
        key = fields[0]
        if (len(fields) != 7 or not re.fullmatch(r"[A-Za-z0-9_.-]+(/[A-Za-z0-9_.-]+)+", key)
                or ".." in key or key in result or not fields[start].isdigit()
                or not re.fullmatch("[0-9a-f]{64}", fields[start + 1])):
            raise ValueError(f"Invalid normalized catalog entry {key}")
        result[key] = int(fields[start]), fields[start + 1]
    if len(result) != 351:
        raise ValueError("Incomplete sdtools/normalized.tsv")
    return result


def validate(root, edition):
    for name, (size, expected) in normalized(edition).items():
        path = root / name
        if (not path.is_file() or path.resolve() != path or path.is_symlink()
                or getattr(path.lstat(), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
                or path.stat().st_size != size):
            raise ValueError(f"Missing or incompatible {edition} input {name}")
        with path.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
                raise ValueError(f"SHA-256 mismatch for {edition} input {name}")


# Keep in sync with world_checks.h and WideUv::directory. Only custom
# console roads use narrowed u16 IDs and the 8 MiB visibility allocation.
MAX_ROAD_BATCHES = 40960
MAX_ROAD_CALLS = 8 * 1024 * 1024 // 2
UV_PAGE = struct.Struct("<5I")


def world_groups(path, *, custom):
    with path.open("rb") as stream:
        data = stream.read(32)
    if len(data) != 32:
        raise ValueError(f"Truncated world header in {path}")
    magic, points, snaps, groups, cars, calls, vertices, indices = struct.unpack("<8I", data)
    batch_limit, call_limit = (MAX_ROAD_BATCHES, MAX_ROAD_CALLS) if custom else (30000, 3000000)
    if (magic != 0x324C5351 or not 16 <= points <= 8192 or not 0 < snaps <= 2048
            or not 0 < groups <= batch_limit or not 0 < calls <= call_limit or cars > 1024
            or not 0 < vertices <= 2000000 or not 0 < indices <= 4100000):
        raise ValueError(f"World exceeds 3DS limits in {path}: {struct.unpack('<8I', data)}")
    return groups


def check_uv_index(pages, size, world_groups_by_key=None):
    if len(pages) > 128:
        raise ValueError("Too many 3DS UV pages")
    keys = set()
    cursor = 0
    for key, offset, patches, vertices, groups in pages:
        if (key in keys or offset != cursor or not 0 < groups <= MAX_ROAD_BATCHES
                or not 0 < 3 * patches <= vertices < 65535
                or (world_groups_by_key is not None and world_groups_by_key.get(key) != groups)):
            raise ValueError(f"Invalid UV page for road {key}")
        keys.add(key)
        cursor += 16 * patches + 20 * vertices
    if cursor != size:
        raise ValueError("UV pages do not cover uv33.bin")


def check_table(path):
    """Reject stale PC offsets or damaged table spans before packing."""
    with path.open("rb") as f:
        length = f.seek(0, 2)
        if path.name == "lamp39.bin":
            f.seek(-12, 2)
            links, routes, magic = struct.unpack("<II4s", f.read(12))
            start = length - 12 - links * 12 - routes * 2
            if (links, routes, magic) != (2528, 571, b"LM54") or start <= 0:
                raise ValueError("Invalid lamp39.bin directory")
            f.seek(start)
            for off, slot, w, h, count, rgba in struct.iter_unpack("<I3H2B", f.read(12 * links)):
                if (slot >= 512 or count not in (1, 2) or rgba > 1 or min(w, h) < 8
                        or max(w, h) > 128 or w & (w - 1) or h & (h - 1)
                        or off + count * (12 + 2 * w * h) > start):
                    raise ValueError("Invalid lamp39.bin span")
            if any(not 0 < size <= 512 for size, in struct.iter_unpack("<H", f.read(routes * 2))):
                raise ValueError("Invalid lamp39.bin route size")
            return

        tag, limit, fmt = {
            "uv33.bin": (b"UV54", 128, UV_PAGE.format),
            "book33.bin": (b"BK54", 72, "<2I"),
            "layers33.bin": (b"LY54", 7940, "<4I"),
            "styles.bin": (b"LY54", 310, "<4I"),
        }[path.name]
        f.seek(-8, 2)
        count, magic = struct.unpack("<I4s", f.read(8))
        start = length - 8 - count * struct.calcsize(fmt)
        if (magic != tag or count > limit or start < 0 or
                (tag != b"UV54" and count != limit)):
            raise ValueError(f"Invalid {path.name} directory")
        f.seek(start)
        rows = struct.iter_unpack(fmt, f.read(length - start - 8))
        if tag == b"UV54":
            check_uv_index(list(rows), start)
            return
        spans = set()
        for row in rows:
            offset, size = row[:2]
            if tag == b"LY54" and (not 0 < row[2] <= 2097152 or row[2] % 4 or row[3] > 1):
                raise ValueError("Invalid vinyl record")
            if not size or offset + size > start:
                raise ValueError(f"Invalid {path.name} span")
            spans.add((offset, size))
        cursor = 0
        for offset, size in sorted(spans):
            if offset != cursor:
                raise ValueError(f"Invalid {path.name} offsets")
            cursor += size
        if cursor != start:
            raise ValueError(f"Incomplete {path.name} payload")


def check_tables(romfs, edition):
    # build_source imports this module as sdtools.editions. The conversion
    # driver executes from the sdtools directory and imports it directly.
    if __package__:
        from .roads import anchors54
    else:
        from roads import anchors54
    anchors54.validate(romfs / "props54.bin", edition)
    for name in ("lamp39.bin", "uv33.bin", "book33.bin", "layers33.bin", "styles.bin"):
        check_table(romfs / name)


def banks(root, edition):
    identity = BANKS[edition]
    images = []
    for name, expected in zip(("GLOBALB.BUN", "INGAMEB.BUN"), identity):
        path = root / "Global" / name
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"Unexpected {edition} edition bank {name}")
        images.append(data)
    # Car type chunk, eight bytes of alignment, then the stock record table.
    marker = struct.pack("<II", 0x34600, 0x1b7b8) + b"\x11" * 8 + b"GOLF\0"
    if images[0].count(marker) != 1:
        raise ValueError("Missing or ambiguous car type table")
    return images[0], images[1], identity[3], images[0].index(marker) + 16


def marks(source, folder=None):
    """Compile and write identical fixed-capacity brake slots on consoles.

    The number of distinct packed vertices differs by edition. Every slot
    contains its own vertex/index counts. Leave padding after the used data
    so that following slots are at the same offset in every offline build.
    """
    slot = 12 + 12 * 16 + 300 * 20 + 500 * 2  # marks46.h and stickers.h
    pattern = r' \{"([A-Z0-9]+)",(\d+)u,(\d+)u,\{(\d+)u,(\d+)u,(\d+)u\},\{'
    seen = set()

    def row(match):
        car, *fields = match.groups()
        ident, size, first, second, third = map(int, fields)
        if car in seen or not 12 <= first < second < third < size:
            raise ValueError(f"Invalid mark offsets for {car}")
        seen.add(car)
        total = first + 3 * slot
        if folder is not None:
            path = folder / (car + ".bin")
            data = path.read_bytes()
            if len(data) != size or struct.unpack_from("<3I", data) != (0x364b524d, ident, size):
                raise ValueError(f"Invalid mark geometry for {car}")
            packed = bytearray(data[:first])
            struct.pack_into("<I", packed, 8, total)
            for i, (start, end) in enumerate(((first, second), (second, third), (third, size)), 1):
                stage, vertices, indices = struct.unpack_from("<3I", data, start)
                if (stage != i or not 0 < vertices <= 300 or not 0 < indices <= 500
                        or end - start != 12 + 12 * 16 + 20 * vertices + 2 * indices):
                    raise ValueError(f"Invalid brake mesh for {car}, tier {i}")
                packed.extend(data[start:end].ljust(slot, b"\0"))
            path.write_bytes(packed)
        return ' {"%s",%du,%du,{%du,%du,%du},{' % (
            car, ident, total, first, first + slot, first + 2 * slot)

    result = re.sub(pattern, row, source.read_text("ascii"))
    if len(seen) != 20:
        raise ValueError("Incomplete marks46.inc table")
    return result.encode("ascii")


def actors(root, edition):
    """Build the same rival archive directory for the exporter and ARM code."""
    original = Path(__file__).resolve().parents[1] / "actors33.inc"
    offsets = {}
    rows = []
    cursor = 0
    # Keep the shared car order and selections. Compressed lengths vary by
    # source. Repeated pairs still share one stored copy in actors33.bin.
    for row in original.read_text("ascii").splitlines():
        match = re.match(r'^\{"([A-Z0-9]+)",([0-3]),([0-3]),', row)
        if not match:
            raise ValueError("Unexpected actors33.inc entry")
        car, tier, group = match.groups()
        params = cursor
        cursor += 100
        spans = []
        for kind in ("ENG", "EXH"):
            key = f"Sound/CAR_{group}/ENG_UG_{tier}/C{group}U{tier}_M0_{kind}_MB.abk"
            if key not in offsets:
                size = (root / key).stat().st_size
                if not 0 < size <= 1048576:
                    raise ValueError(f"Invalid engine bank size {key}")
                offsets[key] = cursor, size
                cursor += size
            spans.append("{%d,%d}" % offsets[key])
        rows.append('{"%s",%s,%s,%d,{%s,%s,{0,0}}},\n' % (car, tier, group, params, *spans))
    digest = hashlib.sha256()
    for key in sorted(offsets):
        digest.update(key.encode("ascii") + b"\0" + hashlib.sha256((root / key).read_bytes()).digest())
    if len(rows) != 80 or len(offsets) != 32 or digest.hexdigest() != BANKS[edition][2]:
        raise ValueError(f"Unexpected {edition} engine banks")
    return "".join(rows).encode("ascii")
