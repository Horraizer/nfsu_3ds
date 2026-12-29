"""Prepare release 50 SD files and a merged RomFS directory. See README.md."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys

import convert
import editions
import m3_files


HERE = Path(__file__).resolve().parent
PHASES = ("field", "cars", "ui", "olympic", "roads")
SQUARE = "3ds/SquareData/v2/"
ROADS = "3ds/UGCareer31/roads30.bin"
ROUTES = "3ds/UGCareer31/routes30.bin"
CANONICAL_ROUTES = "7b169d0722e2e101890a2ff27e687a75e28c1b8da87f763d8e8b0e87177110bf"
MUSIC = SQUARE + "music.ast"
INDEX = SQUARE + "trax.bin"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def bind_m3(records, donor, edition):
    for name, (size, sha) in m3_files.expected(donor, edition).items():
        row = records["romfs/" + name]
        row.update(size=size, sha256=sha, rebuilt_sha256="-")


def catalog(with_addons=True, edition=None, donor="pc"):
    with (HERE / "catalog.tsv").open(encoding="ascii", newline="") as stream:
        rows = list(csv.DictReader(stream, delimiter="\t"))
    result = {}
    for row in rows:
        key = row["path"]
        if (not re.fullmatch(r"(3ds|romfs)/[A-Za-z0-9_./-]+", key)
                or ".." in key or key in result):
            raise ValueError(f"invalid catalog entry {key}")
        row["size"] = int(row["size"])
        result[key] = row
    if len(result) != 996:
        raise ValueError("incomplete sdtools/catalog.tsv")
    for name, identity in m3_files.expected("pc").items():
        key = "romfs/" + name
        row = result.get(key)
        if (not row or row["source"] != m3_files.SOURCES[name]
                or (row["size"], row["sha256"]) != identity or row["rebuilt_sha256"] != "-"):
            raise ValueError(f"invalid sdtools/catalog.tsv entry for {key}")
        if not with_addons:
            del result[key]
    if with_addons:
        bind_m3(result, donor, edition)
    if edition:
        for key, source in editions.EXTRA_OUTPUTS.items():
            result[key] = dict(path=key, source=source, size=None, sha256=None, rebuilt_sha256="-")
        inputs = editions.normalized(edition)
        for row in result.values():
            if row["source"].startswith("pc/"):
                name = row["source"][3:]
                row["size"], row["sha256"] = inputs[name]
                row["rebuilt_sha256"] = "-"
                row["source"] = edition + "/" + name
    return result


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag, label in (
        ("pc", "Underground 1.4 USA or normalized console directory containing Global/"),
        ("addons", "optional M3 GTR directory with M3GTR.bin, M3GTR.garage.bin and M3GTR.audio.bin"),
        ("output", "empty destination for the 3ds/ SD tree"),
        ("work", "empty workspace for romfs/, manifest.json and intermediates"),
    ):
        parser.add_argument("--" + flag, type=Path, help=label, required=flag != "addons")
    parser.add_argument("--edition", choices=editions.ID, help="Normalized console input")
    reuse = parser.add_mutually_exclusive_group()
    reuse.add_argument("--prepared", type=Path,
                       help="import an existing prepared data tree instead of running converters")
    reuse.add_argument("--reuse-grids", type=Path, metavar="DIRECTORY",
                       help="read previously generated grids from a separate WORK/worlds directory")
    args = parser.parse_args()
    if args.edition and (args.prepared or args.reuse_grids):
        parser.error("--prepared and --reuse-grids are PC-only")
    for key, value in vars(args).items():
        if value is None or key == "edition":
            continue
        path = value.resolve()
        flag = "--" + key.replace("_", "-")
        if not str(path).isascii():
            parser.error(f"{flag} must be an ASCII path for the native tools")
        if key in ("work", "output"):
            if path.exists() and (not path.is_dir() or any(path.iterdir())):
                parser.error(f"{flag} must be empty or absent: {path}")
        elif not path.is_dir():
            parser.error(f"{flag} directory missing: {path}")
        setattr(args, key, path)
    if args.output.is_relative_to(args.work) or args.work.is_relative_to(args.output):
        parser.error("--output and --work must be separate, non-nested directories")
    inputs = [args.pc]
    if args.addons is not None:
        inputs.append(args.addons)
    if args.prepared:
        if (args.prepared / "fix41/fs33").is_dir():
            # The legacy parent also contains independent project worktrees.
            inputs.extend(args.prepared / folder for folder in
                          ("fix33", "fix41", "fix44", "fix49d", "sprint29"))
        else:
            inputs.append(args.prepared)
    for dest in (args.output, args.work):
        if args.reuse_grids and (dest.is_relative_to(args.reuse_grids)
                                 or args.reuse_grids.is_relative_to(dest)):
            parser.error(f"--reuse-grids must be separate from both destinations: {dest}")
        if any(dest.is_relative_to(p.resolve()) for p in inputs):
            parser.error(f"destination overlaps an input directory: {dest}")
    return args


def prepared_file(root, key):
    # Existing release trees may keep work/ and output/ under a common parent.
    if (root / "fix41/fs33").is_dir():
        if key == ROADS:
            return root / "sprint29/ready31" / key
        if key.startswith("3ds/"):
            return root / "fix33/emutest/user/sdmc" / key
        name = key.removeprefix("romfs/")
        if name in ("cue32.bin", "uv33.bin"):
            return root / "fix44" / name
        if name == "styles.bin" or name.startswith(("marks/", "Sound/NOS/", "Sound/SKIDS/")):
            return root / "fix49d/extras46" / name
        return root / "fix41/fs33" / name
    sub = "work" if key.startswith("romfs/") else "output"
    if (root / sub / key).is_file():
        return root / sub / key
    return root / key


def destination(args, key):
    return (args.work if key.startswith("romfs/") else args.output) / key


def copy_asset(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    with source.open("rb") as src, target.open("xb") as out:
        shutil.copyfileobj(src, out, 1024 * 1024)


def direct_files(args, records):
    errors = []
    donor = None
    if args.addons is not None:
        edition = getattr(args, "edition", None)
        donor = m3_files.identify(args.addons, edition)
        bind_m3(records, donor, edition)
    jobs = []
    for key, row in records.items():
        source = row["source"]
        kind, _, path = source.partition("/")
        if args.prepared and key == MUSIC:
            continue  # Import the exact stream together with the corresponding index.
        if kind in editions.ID and kind == args.edition:
            kind = "pc"  # --pc is the normalized source root for this invocation.
        if kind not in ("pc", "addons"):
            continue
        src = getattr(args, kind) / path
        if not src.is_file():
            errors.append(f"missing input {src}")
        elif src.stat().st_size != row["size"] or digest(src) not in (row["sha256"], row["rebuilt_sha256"]):
            errors.append(f"incompatible input {src}")
        else:
            jobs.append((src, destination(args, key)))
    if errors:
        raise ValueError("\n".join(errors))
    for src, dst in jobs:
        copy_asset(src, dst)
    return donor


def import_assets(args, records):
    errors = []
    for key, row in records.items():
        if "/" in row["source"] and key != MUSIC:
            continue
        p = prepared_file(args.prepared, key)
        if not p.is_file():
            errors.append(f"missing prepared file {p}")
            continue
        copy_asset(p, destination(args, key))
    if errors:
        raise ValueError("\n".join(errors))


def phase(args, name):
    tool = HERE / name / "prepare.py"
    if not tool.is_file():
        raise FileNotFoundError(f"missing converter {tool}")
    cmd = [sys.executable, "-B", "-u", tool]
    for key in ("pc", "addons", "work", "output"):
        value = getattr(args, key)
        if value is not None:
            cmd.extend(["--" + key, value])
    if getattr(args, "edition", None):
        cmd.extend(["--edition", args.edition])
    if name == "roads" and args.reuse_grids:
        cmd.extend(["--reuse-grids", args.reuse_grids])
    log = args.work / "pack" / (name + ".log")
    print(f"Running {name}. See {log}", flush=True)
    with log.open("xb") as stream:
        result = subprocess.run(cmd, cwd=args.work, stdout=stream, stderr=subprocess.STDOUT)
    if result.returncode:
        raise RuntimeError(f"{name} exited {result.returncode}, see {log}")


def import_routes(args, records):
    # Canonical archives use the directory compiled into the executable.
    # Emit the companion SD index as well so stale indexes can be replaced.
    existing = prepared_file(args.prepared, ROUTES)
    road = args.output / ROADS
    target = args.output / ROUTES
    if existing.is_file():
        copy_asset(existing, target)
        return
    if digest(road) != records[ROADS]["sha256"]:
        raise ValueError(f"noncanonical roads require their matching {existing}")
    source = HERE.parent / "port/routes30.inc"
    if not source.is_file():
        source = args.prepared / "sprint29/wide/routes30.inc"
    items = re.findall(r'\{"([^"]+)",(\d+)u,(\d+)u,(\d+)u\}', source.read_text("ascii"))
    if len(items) != 5179 or items != sorted(items):
        raise ValueError(f"incomplete route directory {source}")
    with target.open("xb") as stream:
        stream.write(struct.pack("<III", 0x30335255, road.stat().st_size, len(items)))
        for _, length, offset, parts in items:
            stream.write(struct.pack("<III", int(length), int(offset), int(parts)))


def check_routes(args):
    road = args.output / ROADS
    index = (args.output / ROUTES).read_bytes()
    size = road.stat().st_size
    if len(index) != 12 * 5180 or struct.unpack_from("<III", index) != (0x30335255, size, 5179):
        raise ValueError("routes30.bin header or size does not match roads30.bin")
    rows = list(struct.iter_unpack("<III", index[12:]))
    start = rows[0][1]
    with road.open("rb") as stream:
        stream.seek(start)
        for length, offset, count in rows:
            if (not offset or length > 0x7fffffff or not 0 < count <= min(length, 65535)
                    or offset != stream.tell() or offset + 12 * count > size):
                raise ValueError(f"invalid road directory at byte {offset}")
            total = 0
            for pos, packed, raw, skip, last in struct.iter_unpack("<I4H", stream.read(count * 12)):
                if pos + packed + 1 > start or packed > raw or skip + last > raw:
                    raise ValueError(f"invalid packed page at byte {pos}")
                total += last + 1
            if total != length:
                raise ValueError(f"invalid road member size at byte {offset}")
        if stream.tell() != size:
            raise ValueError("road directory does not cover the end of roads30.bin")


def check_outputs(args, records, errors):
    verified = {}
    previous = {}
    if args.prepared:
        for parent in (args.prepared, args.prepared / "work"):
            manifest = parent / "manifest.json"
            if manifest.is_file():
                prior = json.loads(manifest.read_text("ascii"))
                if not isinstance(prior, dict) or not isinstance(prior.get("files"), dict):
                    raise ValueError(f"invalid manifest {manifest}")
                if prior.get("complete"):
                    previous = prior["files"]
                    if getattr(args, "addons", None) is not None:
                        donor = m3_files.manifest_donor(previous)
                        if (not donor or prior.get("donor", "pc") != donor
                                or records["romfs/" + m3_files.AUDIO]["sha256"]
                                != m3_files.expected(donor)[m3_files.AUDIO][1]):
                            raise ValueError(f"Wrong prepared Most Wanted donor in {manifest}")
                break

    for key, row in records.items():
        p = destination(args, key)
        if not p.is_file() or p.is_symlink():
            errors.append(f"missing output {key} from {row['source']}")
            continue
        size = p.stat().st_size
        actual = digest(p)
        status = "reference"
        edition = getattr(args, "edition", None)
        generated = (edition and "/" not in row["source"]
                     and key.removeprefix("romfs/") not in m3_files.M3_FILES)
        if generated:
            # Console products come only from this invocation's checked inputs.
            # Never compare their dimensions or hashes against the PC release.
            status = edition
        elif actual != row["sha256"]:
            if actual == row["rebuilt_sha256"]:
                status = "stock" if key in (MUSIC, INDEX) else "zeroed_padding"
            elif key == ROADS:
                # Compressed page addresses depend on the compressor version.
                # Only the roads stage may produce a noncanonical pair.
                status = "rebuilt"
                if args.prepared and actual != previous.get(key, {}).get("sha256"):
                    errors.append(f"rebuilt {key} requires the matching work/manifest.json")
            else:
                errors.append(f"SHA-256 mismatch {key} ({row['source']}): {actual}")
                status = "mismatch"
        elif edition:
            status = edition
        if not size or (not generated and key != ROADS and size != row["size"]):
            errors.append(f"wrong size {key} ({row['source']}): {size}, expected {row['size']}")
        verified[key] = dict(size=size, sha256=actual, source=row["source"], status=status)
    if MUSIC in verified and INDEX in verified and verified[MUSIC]["status"] != verified[INDEX]["status"]:
        errors.append("music.ast and trax.bin are from different stream versions")
    if ROADS in verified:
        try:
            check_routes(args)
            p = args.output / ROUTES
            hashed = digest(p)
            if verified[ROADS]["status"] == "reference" and hashed != CANONICAL_ROUTES:
                errors.append("routes30.bin is not the matching canonical road directory")
            if previous and previous.get(ROUTES, {}).get("sha256") != hashed:
                errors.append("routes30.bin differs from the prepared manifest")
            verified[ROUTES] = dict(size=p.stat().st_size, sha256=hashed, source="roads", status="index")
        except (OSError, ValueError, struct.error) as exc:
            errors.append(f"{ROUTES}: {exc}")
    for root, prefix in ((args.work / "romfs", "romfs"), (args.output / "3ds", "3ds")):
        for p in root.rglob("*"):
            rel = prefix + "/" + p.relative_to(root).as_posix()
            if not rel.isascii() or p.is_symlink() or (p.is_file() and rel not in records and rel != ROUTES):
                errors.append(f"unexpected output {rel}")
    return verified


def main():
    if not __debug__:
        raise SystemExit("run with assertions enabled")
    args = arguments()
    records = catalog(with_addons=args.addons is not None, edition=args.edition)
    args.work.mkdir(exist_ok=True, parents=True)
    args.output.mkdir(exist_ok=True, parents=True)
    (args.work / "romfs").mkdir()
    report = args.work / "manifest.json"
    errors = []
    verified = {}
    donor = None
    try:
        if args.edition:
            editions.validate(args.pc, args.edition)
        donor = direct_files(args, records)
        if args.prepared:
            print("Importing prepared assets", flush=True)
            import_assets(args, records)
            import_routes(args, records)
        else:
            convert.run(args.pc, args.work, args.output)
            for name in PHASES:
                phase(args, name)
    except (OSError, ValueError, RuntimeError, struct.error) as exc:
        errors.extend(str(exc).splitlines())
    try:
        verified = check_outputs(args, records, errors)
        if not errors and m3_files.manifest_donor(verified, args.edition) != donor:
            errors.append("Unexpected Most Wanted donor in the prepared files")
        if args.edition and not errors:
            editions.check_tables(args.work / "romfs", args.edition)
    except (OSError, AttributeError, KeyError, TypeError, ValueError, struct.error) as exc:
        errors.append(f"verification failed: {exc}")
    complete = not errors and len(verified) == len(records) + 1
    result = dict(complete=complete, errors=errors, files=verified)
    if donor:
        result["donor"] = donor
    if args.edition:
        result["edition"] = args.edition
    report.write_text(json.dumps(result, indent=2) + "\n", encoding="ascii")
    if not complete:
        for line in errors[:8]:
            print("ERROR:", line, file=sys.stderr)
        print(f"Incomplete data. {len(errors)} errors. See {report}", file=sys.stderr)
        return 2
    print(f"Verified {len(verified)} files. Manifest: {report}")
    print(f"SD tree: {args.output / '3ds'}")
    print(f"Pack {args.work / 'romfs'} as {args.output / '3ds/UGData/career50.romfs'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
