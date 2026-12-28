# 3DS roads

Run the top-level SD preparer for an ordinary installation. This stage uses
the owner's unmodified Underground 1.4 USA PC installation, the host port
build and the earlier SD preparation stages. It never reads game data from
an emulator, a console or an existing installation on SD.

For a separate run, set PORT_ROOT to the host source directory containing
include, src and build-release with the generated headers and libnfsu_*.a.
Use the same 64-bit GCC toolchain as that build, with OpenMP enabled.
The Python dependencies are NumPy and SciPy. Set LZ4_LIBRARY to the host
LZ4 shared library if the loader cannot find it. The host and player use
the same fixed-width little-endian layouts.

    py -3.12 -B sdtools/roads/prepare.py --pc PC --addons ADDONS --output OUT --work WORK

Use the same WORK and OUT as the preceding stages. The common --addons
argument identifies the protected input directory. These road converters
use no add-on content. The required prior outputs are as follows.

* The pack stage writes OUT/3ds/SquareData/v2/square.bin.
* The field stage builds the setup, skid and shell converters under
  WORK/field. Its first grid supplies WORK/romfs/grids/1/CAR/field.bin.
* The Olympic stage writes sight.bin, wide.bin and paving.bin under
  WORK/romfs.

The survey generates sight, dir31, detail40, olympic30.bin and uv33.bin
in WORK/romfs. The grid pass produces the event and car directories in
WORK/worlds. The archive pass reads each member back through the new
directory. Keep OUT/3ds/UGCareer31/roads30.bin and routes30.bin together.
WORK/routes30.inc is a host diagnostic and is not needed on the SD card.

## Reuse a completed grid pass

The slowest stage can be reused from a private local work directory.

    py -3.12 -B sdtools/roads/prepare.py --pc PC --addons ADDONS --output OUT --work WORK --reuse-grids PREVIOUS/worlds

The argument is the directory containing the numeric grid directories.
The preparer checks every required member against the expected grid
content before using it. Missing files, changed payloads and incompatible
layouts cause an error. Only ABI alignment gaps are zeroed. The survey
still runs from the PC files. The field executables are unnecessary when
reusing a verified grid pass.

## Check archive validation

    py -3.12 -B sdtools/roads/test_archive.py -v

The synthetic tests exercise grid identity, shared page bounds and
directory validation without any PC game assets.

## Compare a previous local archive

    py -3.12 -B sdtools/roads/verify.py --pack OUT/3ds/UGCareer31/roads30.bin --index OUT/3ds/UGCareer31/routes30.bin --reference OLD/roads30.bin --catalog port/routes30.inc

Supply the old archive's corresponding text directory. The verifier
decodes both archives and compares the member names, lengths and contents
in order. Older native C++ records can contain arbitrary bytes in alignment
gaps. The verifier checks that these gaps are zero in the new data and
ignores them only in the old data. Different LZ4 versions can also produce
different compressed bytes and page addresses.
