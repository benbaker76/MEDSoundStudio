# MED SoundStudio 2 — C++ port

MED SoundStudio 2 (RBF Software, 2010; the Windows successor of OctaMED),
rebuilt from its decompilation in C++20 on the same stack as Vortex
Tracker 3: SDL3, OpenGL and Slint, with MIDI through RtMidi. It runs on
Windows, Linux and in the web browser.

![MED SoundStudio playing a 12-track song: track oscilloscopes, VU meters and the spectrum behind the tracker, the sample editor below](docs/images/med-soundstudio.png)

*Dedicated to Ray Burt-Frost of RBF Software.*

## A restoration project

MED SoundStudio for Windows was published by RBF Software, Ray
Burt-Frost's company. When A-EON Technology acquired the Amiga OctaMED
rights in 2015, the Windows MED SoundStudio was not part of that
acquisition, and the PC software has lain dormant ever since. Ray was
disabled and losing his sight; when he could no longer run the business, he
began giving out free keys to the program.

This is a restoration and preservation project: it keeps MED SoundStudio
alive on today's systems, as close to the original as it can be, and is
dedicated to Ray. It was started by a friend of Ray's from the original MED
mailing list, who maintained the MED V2 Wishlist and ran a forum for the
software. It is what Ray would have wanted, had he been able to do it
himself.

The engine is MED's own, ported function by function: songs load, play,
render and save as MED did them. MED's Win32 interface is carried over too:
its menus, toolbars, 55 dialogs, the tracker, the sample and synth editors,
the instrument list and pool, as one window with docked panels. MED's
statically linked Qt is not ported.

On top of MED, as in Vortex Tracker 3:

* **Window themes:** System (follows the desktop), Light or Dark
  (GUI > Window Theme). The tracker defaults to VT3's FruityLoops colours.
* **Visualizations** (Settings > Visualizations): a spectrum analyser and
  each track's VU meter behind the tracker while a song plays, an
  oscilloscope in every track header, and text effects (rainbow, glow).
* **Beat lines highlighted** in the tracker, from the song's Lines/Beat.
* **Icons** beside every menu item (Tabler Icons) and a flat redraw of
  OctaMED's octagon as the program icon.
* **Amiga-packed songs** (PowerPacker, XPK and friends), which MED refused,
  open directly.
* **The web build** keeps your songs and settings in the browser.

## Layout

* `libmed/` — the engine: song model, player, mixer, synth sounds, edit and
  sample operations, file formats (MMD0–3, MOD, S3M, XM, IT, MIDI, WAV/AIFF/
  MAUD/8SVX/RAW), config, MIDI, HighLife and VST-host logic. No UI, no
  device. `libmed/tools/medcli` loads, dumps, renders and saves songs
  headless.
* `app/` — the program: SDL3 for windows, audio and input; OpenGL for the
  tracker, waveforms and MED's custom controls; Slint for the rest.
* `docs/` — `PLAN.md` (architecture, address map, the UI framework),
  `PORTING.md` (rules for porting the decompiled code), `GOLDEN.md` (checks
  against MED.exe).
* `tools/` — the dialog, menu, icon and help generators (`modernize_help.py`
  restyles MED's help from `app/data/help-original`), font generator, build
  scripts.

## Building

    git submodule update --init

**Windows** (Visual Studio 2022, Ninja, a prebuilt static Slint):

    tools\build-windows.bat [path\to\slint\install]     -> build-win\app\MED.exe

**Linux:**

    cmake -B build -DCMAKE_BUILD_TYPE=Release [-DCMAKE_PREFIX_PATH=/path/to/slint/install]
    cmake --build build -j                              -> build/app/MED

Without an installed Slint, CMake fetches and builds it (needs Rust).

**Web** (Emscripten, Slint built for wasm32-unknown-emscripten):

    tools/build-web.sh [path/to/slint-wasm-install]     -> build-web/app/MED.html
    cd build-web/app && python3 -m http.server 8000      # http://localhost:8000/MED.html

**The engine alone** (no SDL, Slint or Rust):

    cmake -B build -DMED_BUILD_APP=OFF
    cmake --build build -j
    build/libmed/medcli render "Mods/song.med" song.wav --max-seconds 60

## Command line

    MED [song] [--cfg MED.cfg] [--play] [--command id]... [--dialog id]
        [--screenshot file.png [--screenshot-ms T]]

`--command` runs one of MED's command ids at start (40043 opens the sample
editor ...), and `--screenshot` saves the window and quits: for checks.

## Credits

MED SoundStudio: from an original Amiga program by Teijo Kinnunen; Windows
versions by Andrew Philpotts, James Killian, Ray Burt-Frost and George
Yohng; RBF Software. The full credits are in the program (Help > Credits &
Thanks).

## Licence

The port's source code is licensed under the GNU General Public License,
version 3: see [LICENSE](LICENSE), with an additional permission to combine
it with the HighLife sampler engine and Slint: see
[LICENSE-EXCEPTION.md](LICENSE-EXCEPTION.md). Third-party components and the demo songs
keep their own licences: see [THIRD-PARTY.md](THIRD-PARTY.md).
