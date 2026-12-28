# New 3DS data preparation

Use a local English PC Underground 1.4 USA installation and a directory
containing your existing `M3GTR.bin`, `M3GTR.audio.bin` and
`M3GTR.garage.bin`. The converter reads these directories without modifying
them. Keep generated game data private. The scripts do not retrieve assets.

## Convert from PC

Use the full release source tree. The five converter directories under
`sdtools` must be present. On Windows, use Python 3.12 with NumPy and SciPy,
the same GNU C++20 compiler used for the host libraries, an LZ4 DLL
(`lz4-1.dll`) and FFmpeg on PATH. Set `PORT_ROOT` to the absolute path of
the shared desktop port tree. Its matching `include`, `src`,
`build-release/generated` and `build-release/libnfsu_*.a` are required.
Use ASCII paths for all native tools and arguments, and two fresh,
non-overlapping directories for output and scratch files.

```powershell
$env:PORT_ROOT = 'C:/port'
py -3.12 -B sdtools/prepare.py --pc C:/games/UG --addons C:/games/Addons --output C:/stage/output --work C:/stage/work
```

First the script copies the PC files listed in `catalog.tsv`. The host
exporters produce the opening course, physics, sound effects, speech and
the playlist index. The music exporter indexes the supplied local stream
and checks each decoded block against the handheld player's buffer size.
The field, cars, UI, Olympic and roads stages run in order. The roads
converter needs intermediates from earlier stages. Leave the workspace
intact until the command exits.

## Reuse a completed grid conversion

When repeating a PC conversion, point `--reuse-grids` at the previous
`work/worlds` directory containing the numbered grid subdirectories.
Choose a fresh output and workspace outside that directory.

```powershell
py -3.12 -B sdtools/prepare.py --pc C:/games/UG --addons C:/games/Addons --output C:/repeat/output --work C:/repeat/work --reuse-grids C:/stage/work/worlds
```

Only the roads stage receives this option. It verifies the existing grid
files, reruns the course survey and creates a new archive and matching
index. All earlier stages still run. This option cannot be combined with
`--prepared`, which skips all converters.

## Import prepared data

To reuse an earlier conversion without building desktop converters, add
`--prepared C:/stage` and use new destinations. The source directory should
contain `output/3ds` and `work/romfs`, or `3ds` and `romfs` side by side.
Include the original `work/manifest.json` (or `manifest.json` for side-by-side
data) and the matching `routes30.bin` for regenerated packs. A packed SD
image alone does not contain the required unpacked RomFS tree.

The legacy development layout is also accepted. Point `--prepared` to
the directory containing these inputs.

| Source relative to the prepared directory | Content |
| --- | --- |
| `fix33/emutest/user/sdmc/3ds/SquareData/v2` | Square and matching music stream/index |
| `fix41/fs33` | Base RomFS |
| `fix49d/extras46` | Additional styles and marks |
| `fix44/cue32.bin`, `fix44/uv33.bin` | Additional runtime data |
| `sprint29/ready31/3ds/UGCareer31/roads30.bin` | Packed roads |
| `sprint29/wide/routes30.inc` | Canonical directory when `port/routes30.inc` is absent |

Both import layouts use the supplied PC and add-on files for direct copies.
The prepared music stream stays paired with its own playlist index.

## Verify and package

A successful command writes `work/manifest.json` with `complete` set to
`true`. On a conversion failure, check the first error, the named stage
log and the missing paths in the manifest. Start the next run with empty
directories. Never deploy a partial result.

The catalog records the reference hashes. The stock music stream and its
index differ from the historical stream. Sanitized structure padding can
also change physics records and compressed road offsets. The manifest
records which files differ and includes SHA-256 hashes of the actual files.
The tool checks every road entry against its packed spans.

From the integrated executable source tree, pack the merged RomFS with
the release build tool and the devkitPro host utilities.

```powershell
py -3.12 -B build_source.py --pack-romfs C:/stage/work/romfs --output C:/stage/output
```

The SD data tree is now under `output/3ds`. Keep
`UGCareer31/roads30.bin` and `UGCareer31/routes30.bin` together.
`UGData/career50.romfs` must include the base and extra assets. The
executable is built separately. The converter never opens a device or
touches a save profile.
