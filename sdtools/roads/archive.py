"""Write the road assembler's page stream and the matching runtime directory."""

import ctypes as ct
import ctypes.util
import functools
import hashlib
import os
import re
import shutil
import struct
import tempfile
from pathlib import Path

from padding import normalized

PAGE = 65536
WINDOW = 524288
SPAN = struct.Struct("<I4H")
ROW = struct.Struct("<III")
TAG = 0x30335255


def catalog(path):
    rows = {}
    for line in path.read_text("ascii").splitlines():
        match = re.fullmatch(
            r'\{"(\d+/(?:[A-Z0-9]+/)?[a-z0-9]+\.(?:bin|dat))",'
            r"(\d+)u,\d+u,\d+u\},",
            line,
        )
        if not match or match[1] in rows:
            raise ValueError(f"Unexpected entry in {path}: {line!r}")
        rows[match[1]] = int(match[2])
    if not rows or list(rows) != sorted(rows):
        raise ValueError("Road names must be sorted and unique")
    return rows


def load_lz4():
    path = (
        os.environ.get("LZ4_LIBRARY")
        or shutil.which("lz4-1.dll")
        or shutil.which("liblz4-1.dll")
        or shutil.which("liblz4.dll")
        or ctypes.util.find_library("lz4-1")
        or ctypes.util.find_library("lz4")
    )
    if not path:
        raise RuntimeError("Set LZ4_LIBRARY to the path of the host LZ4 library")
    return ct.CDLL(path)


class Pages:
    def __init__(self, out, gear, library):
        self.out = out
        self.lz4 = library
        self.split = ct.CDLL(str(gear)).split
        self.ends = (ct.c_int * (WINDOW // 240 + 1))()
        self.buffer = ct.create_string_buffer(PAGE * 2)
        self.data = bytearray()
        self.pages = []
        self.chunks = {}

    def flush(self, level=9):
        if not self.data:
            return
        raw = bytes(self.data)
        size = self.lz4.LZ4_compress_HC(raw, self.buffer, len(raw), len(self.buffer), level)
        if size <= 0:
            raise ValueError("LZ4 compression failed")
        encoded = self.buffer[:size] if size < len(raw) else raw
        self.pages.append((self.out.tell(), len(encoded), len(raw)))
        self.out.write(encoded)
        self.data.clear()

    def contiguous(self, data):
        # Large map files stream in order. Keep full-page sequential reads.
        self.flush()
        for at in range(0, len(data), PAGE):
            self.data.extend(data[at : at + PAGE])
            yield len(self.pages), 0, len(self.data)
            self.flush(6)

    def shared(self, data):
        # Identical textures, meshes and simulation tables often occur at
        # different offsets in different grids. Find their content boundaries.
        for at in range(0, len(data), WINDOW):
            raw = data[at : at + WINDOW]
            start = 0
            count = self.split(raw, len(raw), self.ends)
            for end in self.ends[:count]:
                chunk = raw[start:end]
                start = end
                part = self.chunks.get(chunk)
                if part is None:
                    if len(self.data) + len(chunk) > PAGE:
                        self.flush()
                    part = (len(self.pages), len(self.data), len(chunk))
                    self.chunks[chunk] = part
                    self.data.extend(chunk)
                yield part

    def append(self, data, sequential):
        pieces = self.contiguous(data) if sequential else self.shared(data)
        parts = []
        for page, pos, size in pieces:
            if parts and parts[-1][0] == page and sum(parts[-1][1:]) == pos:
                parts[-1][2] += size
            else:
                parts.append([page, pos, size])
        assert sum(part[2] for part in parts) == len(data)
        assert 0 < len(parts) <= 65535
        return parts

    def write_table(self, parts):
        for index, pos, length in parts:
            start, coded, raw = self.pages[index]
            assert pos + length <= raw
            self.out.write(SPAN.pack(start, coded - 1, raw - 1, pos, length - 1))


# Digests bind names, lengths and decoded PC USA payloads. Compressor
# output and host ABI padding have no effect on these identities.
# A 56 cache carries the old drag playlist clocks. Drive chooses the clock
# after staging, so either complete cache is usable without rewriting the SD.
GRID_DIGEST = "330ad9ffe757f01b37a0d96be341074c6e242d91058ec3d1cfb14a470485be65"
LEGACY_GRID_DIGEST = "e4d26307c181e47716b85de2df561d308cf33825b0ae07f8142dc15a2b28f2e8"
WORLD_DIGEST = "af3b5cffbe4f3b48cd97995c8ad3f81e57ae194537b0e2fb8a29744851dd878c"
ROMFS_DIGEST = "d21771e67d38bae5e14b1f7810941b5f3618a07acf7cda005b58cb43be125ad2"


def validate_romfs(romfs, edition=None):
    files = [p for group in ("dir31", "detail40", "sight") for p in (romfs / group).glob("*.bin")]
    files.extend([romfs / "uv33.bin", romfs / "olympic30.bin"])
    if edition:
        files.append(romfs / "props54.bin")
    digest = hashlib.sha256()
    for path in sorted(files, key=lambda p: p.relative_to(romfs).as_posix()):
        name = path.relative_to(romfs).as_posix()
        data = path.read_bytes()
        digest.update(
            name.encode("ascii")
            + b"\0"
            + struct.pack("<I", len(data))
            + hashlib.sha256(data).digest()
        )
        if not data:
            raise ValueError(f"Empty road RomFS component {name}")
    if edition and len(files) != 75:
        raise ValueError("Incomplete road RomFS")
    if not edition and digest.hexdigest() != ROMFS_DIGEST:
        raise ValueError(f"Unexpected road RomFS content: {digest.hexdigest()}")
    print(f"Verified {len(files)} road RomFS files", flush=True)


def validate_content(names, hashes, grids):
    digest = hashlib.sha256()
    for name, size in names.items():
        if (name.count("/") == 2) == grids:
            digest.update(name.encode("ascii") + b"\0" + struct.pack("<I", size) + hashes[name])
    expected = (GRID_DIGEST, LEGACY_GRID_DIGEST) if grids else (WORLD_DIGEST,)
    if digest.hexdigest() not in expected:
        group = "grid" if grids else "world"
        raise ValueError(f"Unexpected {group} content: {digest.hexdigest()}")


def payload(path, name, size):
    if path.stat().st_size != size:
        raise ValueError(f"Wrong size for {path}, expected {size} bytes")
    return normalized(name, path.read_bytes())


def validate_cache(names, directory):
    hashes = {
        name: hashlib.sha256(payload(directory / name, name, size)).digest()
        for name, size in names.items()
        if name.count("/") == 2
    }
    validate_content(names, hashes, True)
    print(f"Verified {len(hashes)} cached grid members", flush=True)


def assemble(names, source, folder, work, gear, edition=None):
    if edition:
        # Names and order form the shared runtime ABI. Every length and
        # page address comes from this edition's own fresh assets.
        names = {key: source(key).stat().st_size for key in names}
        if len(names) != 5179 or any(not 0 < n <= 0x7fffffff for n in names.values()):
            raise ValueError("Invalid console road directory")
    folder.mkdir(parents=True, exist_ok=True)
    # A failed comparison must not replace an existing valid SD pack.
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        staged = Path(tmp)
        write_archive(names, source, staged, work, gear, edition)
        for name in ("roads30.bin", "routes30.bin"):
            (staged / name).replace(folder / name)


def write_archive(names, source, folder, work, gear, edition=None):
    pack = folder / "roads30.bin"
    index = folder / "routes30.bin"
    library = load_lz4()
    digests = {}
    unique = {}
    rows = []
    lines = []

    def order(name):
        key, *rest = name.split("/")
        return len(rest) == 1, rest[-1], int(key), name

    with pack.open("wb") as out:
        pages = Pages(out, gear, library)
        last = None
        for name in sorted(names, key=order):
            path = source(name)
            data = payload(path, name, names[name])
            if path.name != last:
                pages.flush()
                last = path.name
            digest = hashlib.sha256(data).digest()
            digests[name] = digest
            if digest not in unique:
                unique[digest] = pages.append(data, name.count("/") == 1)
        pages.flush()
        if not edition:
            validate_content(names, digests, True)
            validate_content(names, digests, False)
        for name, size in names.items():
            parts = unique[digests[name]]
            if not 0 < len(parts) <= min(size, 65535):
                raise ValueError(f"Invalid page count for {name}")
            rows.append(ROW.pack(size, out.tell(), len(parts)))
            lines.append(f'{{"{name}",{size}u,{out.tell()}u,{len(parts)}u}},\n')
            pages.write_table(parts)
        total = out.tell()
        del pages
    index.write_bytes(ROW.pack(TAG, total, len(rows)) + b"".join(rows))
    (work / "routes30.inc").write_bytes("".join(lines).encode("ascii"))
    check(pack, index, digests, library)
    print(f"Verified {len(rows)} members in {pack.name} ({total} bytes)", flush=True)


def members(pack, index, names, library):
    """Read the generated SD data using only the runtime index and sorted names."""
    table = index.read_bytes()
    tag, total, count = ROW.unpack_from(table)
    assert tag == TAG and total == pack.stat().st_size
    assert count == len(names) and len(table) == ROW.size * (count + 1)
    with pack.open("rb") as f:

        @functools.lru_cache(maxsize=128)
        def page(offset, coded, raw):
            f.seek(offset)
            data = f.read(coded)
            assert len(data) == coded <= raw <= PAGE
            if coded == raw:
                return data
            result = ct.create_string_buffer(raw)
            if library.LZ4_decompress_safe(data, result, coded, raw) != raw:
                raise ValueError(f"Bad LZ4 page at offset {offset}")
            return result.raw

        data_end = cursor = ROW.unpack_from(table, ROW.size)[1]
        for i, name in enumerate(names, 1):
            size, start, parts = ROW.unpack_from(table, i * ROW.size)
            assert start == cursor and 0 < parts <= min(size, 65535)
            cursor += SPAN.size * parts
            f.seek(start)
            spans = f.read(SPAN.size * parts)
            assert len(spans) == SPAN.size * parts
            data = bytearray()
            for offset, code, plain, pos, length in SPAN.iter_unpack(spans):
                assert offset + code < data_end and pos + length <= plain
                data.extend(page(offset, code + 1, plain + 1)[pos : pos + length + 1])
            assert len(data) == size
            yield name, data
        assert cursor == total


def check(pack, index, hashes, library):
    for name, data in members(pack, index, sorted(hashes), library):
        if hashlib.sha256(data).digest() != hashes[name]:
            raise ValueError(f"Readback mismatch for {name}")
