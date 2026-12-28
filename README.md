# Underground for New Nintendo 3DS

A native homebrew port of Need for Speed Underground (2003). The upper
screen shows the race. The lower screen carries the map and controls.
The target is the New 3DS family in 2D. This is a development build.

**[Build your copy](builder/README.md)** | **[Progress and checks](PROGRESS_50.md)** |
[Switch](https://github.com/Horraizer/nfsu_switch) |
[Vita](https://github.com/Horraizer/nfsu_vita) |
[New 3DS](https://github.com/Horraizer/nfsu_3ds)

## Build 50 on Windows

1. Get the [source ZIP](https://github.com/Horraizer/nfsu_3ds/archive/refs/tags/ports-50.zip)
   and extract it to a short path such as D:/Ports/UG.
2. Install Python 3.12 including Tk. Run **Build.cmd** and select **Python packages**.
3. Select your console, the PC Underground 1.4 USA folder and the matching
   Most Wanted (2005) PC installation for the M3 GTR. The donor can be
   a folder, ZIP, 7z or ISO containing those installed files. A console
   image or a disc containing only an installer will not work.
4. Click **Check inputs**. Set up the [SDK and tools](builder/README.md#console-tools-and-installation)
   for your target, or supply a trusted local gameplay build. New 3DS
   still needs the data conversion tools. Select an output parent and
   click **Build**. Copy only the finished output. Keep your saves.

These repositories contain source and development notes. Game data and
console SDKs stay on your computer. The builder can fetch another target's
source with Git. Select the current platform to use the local checkout.

## Install on New 3DS

Merge the entire output **3ds/** directory into the SD root. Open
**UGCareer50** in Homebrew Launcher. Keep UGData, UGCareer31 and
SquareData/v2 beside the launcher. The directory named UGCareer31
contains a road pack and its matching index. Keep those files together.
The new program does not require an older 3DSX or an emulator SD image.

The PC prepares world data, race grids, car models, UI and media
before copying to the SD card. A complete conversion is CPU-intensive.
For repeated builds see [conversion and reuse](sdtools/README.md).

## Source map

- [Application build](BUILD_SOURCE.md) lists the toolchain and build steps.
- [core](core), [bridge46](bridge46), [port](port) and the root game sources
  contain simulation, platform integration, rendering, UI and streaming.
- [host](host) contains the desktop libraries for the asset converters.
- [sdtools](sdtools) creates the SD and RomFS inputs from local game files.

## Project notices

Unofficial fan project. The game and trademarks belong to their respective
owners. There is no affiliation with EA, Nintendo or Sony. Publication
of the source does not grant rights to game content. The movie decoder
includes adaptations from FFmpeg n7.1 under LGPL 2.1. See the
[license](host/third_party/ffmpeg-LGPL-2.1.txt). Other code has no
repository-wide license grant.
