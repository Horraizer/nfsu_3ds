# ![Need for Speed Underground for New Nintendo 3DS](art/3ds.svg)

**[Download UG Builder 56 for Windows (ZIP)](https://github.com/Horraizer/nfsu_3ds/releases/download/ports-56/UG-Builder-56.zip)** | [Release page](https://github.com/Horraizer/nfsu_3ds/releases/tag/ports-56) | [Status and limits](STATUS.md)

Watch the road on the upper screen and follow the map on the lower one.
This experimental native port of **Need for Speed Underground (2003)**
targets the **New Nintendo 3DS family** in 2D. Windows prepares the roads,
race grids, cars and media from your copy before they go on the SD card.

[Switch](https://github.com/Horraizer/nfsu_switch) | [PS Vita](https://github.com/Horraizer/nfsu_vita) | **New 3DS** | [Builder guide](builder/README.md)

## Bring your own game

**The kit contains no retail game files.** Choose one Underground edition.
The builder converts your files locally on Windows. Keep the output private.

| Underground (2003) | Choose this input |
| --- | --- |
| PC 1.4 USA, English | Installed folder containing `Cars`, `Global` and `Tracks` |
| PlayStation 2 USA | `SLUS_208.11` ISO |
| GameCube USA | `GNDE69` ISO or GCM |
| Original Xbox | `45410047` extracted folder containing `default.xbe` |

**Optional BMW M3 GTR.** For Quick Race and New Game+, select your
[matching Most Wanted PC installation](builder/README.md) or the
PS2 USA Black Edition ISO (`SLUS_213.51`). Either works independently
of the Underground source. Leave this row empty for the standard roster.

## Build on Windows

The kit selects the matching 3DSX for your edition. Your PC still needs
to build the data and RomFS. Allow extra time and disk space for race grids.

1. Install **64-bit Python 3.12** with the Python launcher and Tcl/Tk.
   Extract the full kit to a short ASCII path such as `D:/UG56`.
2. Set up the [New 3DS conversion tools](STATUS.md#windows-setup).
3. Run **Build.cmd** at the kit root. Keep the console window open.
   If the browser stays closed, open the printed `127.0.0.1` address.
4. Choose Underground, optionally add Most Wanted, then select
   **New 3DS**. Use the file picker for large images.
5. Pick an SD folder or ZIP and an output parent outside the kit and games.
   Start the build. Wait for completion, then open `UG-3ds-56` or
   extract the finished ZIP.

## Install on New 3DS

1. Back up your profiles in `sdmc:/3ds/UGCareer/`. Keep saves separate
   from generated content.
2. Copy the complete output **3ds/** directory to the SD root. Keep these
   paths from one build together.

   ```text
   3ds/UGCareer50/UGCareer50.3dsx
   3ds/UGData/career50.romfs
   3ds/UGCareer31/roads30.bin
   3ds/UGCareer31/routes30.bin
   3ds/SquareData/v2/
   ```

3. Start **UGCareer50** in Homebrew Launcher. The numbers in the paths
   are intentional. `UGCareer31` holds road data. You only launch the
   3DSX in `UGCareer50`.

When changing editions or removing the BMW, use fresh data directories.
Mixing a 3DSX, road index or RomFS from different builds can break loading.

## Driving on two screens

| Action | Input |
| --- | --- |
| Steer or change lanes | Circle Pad or D-pad left / right |
| Accelerate / brake | A or R / B or L |
| Nitrous when fitted, outside Drift | Y |
| Handbrake outside Drag | D-pad up, or Y in Drift |
| Shift up / down in Drag | D-pad up / down |
| Shift up / down with manual gears outside Drag | ZR / ZL |
| Reset the car | C Stick up |
| Pause / resume | START |
| Confirm / back in menus | A / B |

**After the finale**, if eligible events remain, select **Retry events**
to open the map. When both choices are visible, press Up from that first
cell and then A for the separate **New Game+** confirmation. See
[what changed in the career menu](STATUS.md#after-the-finale).

## Project notes

[Application build](BUILD_SOURCE.md) | [Data conversion and reuse](sdtools/README.md) | [Source map](STATUS.md#source-map)

Old 3DS performance and stereoscopic rendering are outside the tested scope.
[Report a problem](https://github.com/Horraizer/nfsu_3ds/issues) with your edition, build and steps.
Keep game files, saves and personal details out of reports.

Unofficial fan project, unaffiliated with EA or Nintendo. The game and trademarks
belong to their respective owners. See [credits and licensing](STATUS.md#credits-and-licensing).
