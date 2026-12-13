# MED SoundStudio 2 — C++ port

MED SoundStudio 2 (RBF Software, 2010; the Windows successor of OctaMED)
rebuilt from its decompilation in C++20, on the same stack as Vortex
Tracker 3: SDL3, OpenGL and Slint, MIDI through RtMidi. MED's statically
linked Qt is not ported; its Win32 interface is carried over to Slint and GL.

* `libmed/` — the engine: song model, player, mixer, synth sounds, edit and
  sample operations, file formats (MMD0–3, MOD, S3M, XM, IT, MIDI, WAV/AIFF/
  MAUD/8SVX/RAW), config, MIDI and VST-host logic. No UI, no device.
  `libmed/tools/medcli` loads, dumps, renders and saves songs headless.
* `app/` — the program (SDL3 + OpenGL + Slint). In progress.
* `docs/` — `PLAN.md` (architecture, address map, HighLife), `PORTING.md`
  (rules for porting the decompiled code), `GOLDEN.md` (checks against MED.exe).
* `analysis/` — the reverse engineering: symbol map, struct layouts, the
  decompiled code per module with names, notes, MED.exe's UI resources.
* `tools/` — resource / toolbar extraction, disassembler, the analysis
  build scripts, icon and font generators.

## Building

    git submodule update --init
    cmake -B build -DMED_BUILD_APP=OFF
    cmake --build build -j
    build/libmed/medcli render "Mods/song.med" song.wav --max-seconds 60

The app (`MED_BUILD_APP=ON`, default) fetches SDL3, RtMidi and Slint (Rust
toolchain needed unless an installed Slint is found).

## Status

libmed builds warning-free and plays, renders and re-saves the songs MED
ships with (see docs/GOLDEN.md). HighLife instruments and MP3 samples are
stubs for now; the UI port has not started.

Third-party components and licences: THIRD-PARTY.md.
