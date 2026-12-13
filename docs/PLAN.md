# MED SoundStudio 2 in C++ — plan

MED SoundStudio 2 (RBF Software, Windows, build of Sep 14 2010) rebuilt from
its decompilation (`MED Soundstudio/MED.c`, Hex-Rays, 34,625 functions) in
C++20 with SDL3, OpenGL and Slint, the same stack and layout as Vortex
Tracker 3 (`D:\Projects\GitHub\VortexTracker`). The original's Win32 UI is
ported over to Slint and GL window by window; its statically linked Qt 4 is
not ported.

## Layout

```
libmed/           the engine: song model, player, mixer, synth sounds, edit
  include/med/    operations, file formats, config, MIDI and VST-host logic
  src/            Core/ Formats/ Ops/ SampleOps/ Midi/ Vst/ Config/ Util/
  tools/medcli    load / render / dump, headless (golden checks)
app/              the program
  src/platform/   Slint inside the SDL3 window (SdlSlintPlatform, from VT3)
  src/gfx/        GL loader, MSDF text (from VT3)
  src/editor/     MED's GDI windows redrawn with GL: tracker, sample editor,
                  synth waveform/volume tables, VU/scopes
  src/dialogs/    the dialogs' logic (MED's DlgProc / MDialog handlers)
  src/audio/      SDL3 audio stream -> libmed (from VT3)
  src/midi/       RtMidi in/out
  ui/             .slint: main window, menus, toolbar, dialogs/*.slint
  ui/images/      the original's bitmaps (toolbar strip, logos)
analysis/         the reverse-engineering: slices, symbol map, struct
                  layouts, resources (dialogs/menus/strings as .rc + JSON)
tools/            extract_resources.py, slint generators, fonts
third_party/      SDL, rtmidi (same pins as VT3; fetched if absent)
```

## Where things come from

| Address range in MED.exe | What | Port |
|---|---|---|
| 0x401000–0x402000 | ASIO SDK driver list | optional Windows ASIO output later; upstream SDK |
| 0x402000–~0x41EF00 | discoDSP HighLife OSS (+ VST2 SDK, CFx effects) | `third_party/highlife` (AlbertJean/highlife @ f5bc66b, BSD-3) behind `med/HighLife.h`; MED's build predates the 2009 refactor, so a compat layer converts MED's chunk format (see below) |
| ~0x41EF40– | mpglib | an upstream decoder (minimp3) behind an adapter |
| 0x41F400–0x4C3000 | MED engine + Win32 UI | **ported** |
| 0x4C3000–0x4DA000 | MED VST host (uses Qt) | **ported**, Qt replaced by std / Slint |
| 0x4DA000–0x510000 | MSVC CRT | no |
| 0x510000–0xAD0000 | Qt 4 | no |
| 0xB50000–0xB60000 | static initializers: config setting registry | **ported** (config schema) |
| 0xDD0000– | byteswap-heavy block (licensing) | no |
| PE resources | 57 dialogs, 6 menus, 686 strings, toolbar, 18 bitmaps; de/fr in oct_de.dll / oct_fr.dll | **generated** into .slint + translations |

## libmed

As libvt: no device, no thread of its own, no UI.

* **Rendering is pulled.** MED rendered through `AudioBuffFiller`/`Mixer` on
  its own thread into DirectSound/ASIO/WinAmp out plugins. Here the app's
  SDL3 audio callback asks libmed for the next block; the mixer state is
  advanced exactly as MED's filler thread did. Player commands (play song /
  block / from line, stop, preview note) are taken under a mutex at the start
  of a block (MED locked `SubSong+5464`'s critical section the same way).
* **MIDI out is a sink.** The player's MIDI events (MIDI instruments, MIDI
  message playback, clock) go to a host-provided sink with a frame offset;
  the app sends them through RtMidi. MIDI in is fed to libmed by the app.
* **UI requests are callbacks.** `OM_Error*` exceptions stay exceptions
  inside libmed and are reported to the host; `SendMessageA(mainWnd, 0x81xx)`
  notifications become a host event callback (song changed, position moved,
  instrument changed …); message boxes and progress go through the host.
* **Port first, refactor second.** Globals (`g_app` and friends) are kept as
  they were so the port can be checked function by function; one `Engine`
  object comes after the golden checks pass.

### Golden checks

MED.exe itself is the reference (it runs under Windows/Wine): for a set of
MMD0–MMD3, MOD, XM and MIDI files, record a render (Record Song As Sample)
and a re-save, and compare with `medcli`'s.

## The Win32 UI, ported to Slint and GL

MED's UI is plain Win32 (`CreateWindowExA`, dialogs from resources, GDI).
The mapping:

| Win32 in MED | Here |
|---|---|
| Main frame `OctaMEDWin` (menu 103, toolbar 241, status bar) | `MainWindow` in `ui/main.slint`; menus generated from the MENU resources, items dispatch the original command ids (40xxx) to `App::OnCommand(id)`, the port of the WM_COMMAND switch |
| MDI-style child windows (tracker, sample editor, instrument list, pool, synth editor …) | panels in the one window (VT3: one window, dialogs inside it) |
| GDI-drawn custom windows: `TrackerWin`/`TrackDispWin`/`TrackHdrWin`/`TrackDataWin`/`LineNumberWin`, `SampleWin`/`SampleEdWin`, synth waveform and table editors, `HexEditClass` | GL views with MSDF text in holes of the Slint layout (VT3's PatternView/SampleView model: a view class that draws, an editor class with the state and input that builds without GL so it can be tested) |
| 57 DIALOG resources + `MDialog` subclasses (`…Dlg`) | `ui/dialogs/<name>.slint` generated from `analysis/resources/en/resources.json` (dialog units → px with the dialog font's base units), then edited by hand; the DlgProc / MDialog handler logic → `app/src/dialogs/<Name>.cpp`, as VT3's Dialogs.cpp: a Slint global per dialog with its fields, `shown`, accepted/cancelled |
| Common controls (list views, combo boxes, spin buttons, track bars, tooltips/balloons) | Slint std-widgets; MED's balloon help → tooltips |
| Toolbars (`CreateToolbarEx` over the 16×16 strip, BITMAP 108: main, sample editor, instrument pool) | Slint toolbars generated from `app/ui/icons/toolbars.json` (button order, separators, gaps for embedded combo boxes, checkable style and the tooltip title/description from MED.exe's command→string table, via `tools/extract_toolbars.py`) |
| The strip's icons | modern **Tabler** outline SVGs (`app/ui/icons/make_icons.py`, the command→icon table there), as VT3: dark strokes recoloured by Slint's `colorize`, a pre-coloured `dark/` set for menus. Where Tabler has no equivalent, the other sets in the Icons folder (`Resilio Sync/Graphics/Icons`) are next |
| String table, menus, dialogs in oct_de.dll / oct_fr.dll | Slint translations (`@tr`), from those resources |
| `WM_HELP` / .chm help | opens the HTML help with the system browser |
| Common file dialogs, MRU, SavedPaths | SDL3 file dialogs; MRU/paths in the config |
| Registry (`MEDRegistryKey`), MED.cfg, ProgKeys.cfg | a config file beside the program (same keys) |
| VST editor windows (Qt `VSTWidget`, `BallSlider`) | native plugin editor in a child SDL window where the platform allows; generic parameter panel in Slint otherwise |

## HighLife

MED embeds discoDSP HighLife instruments and saves them as raw structs.
The public source (`third_party/highlife`, the same as discoDSP's own 2023
upload `reales/HighLife`, GPL-2.0) is the 2009 Andreas Sumerauer
revision; MED.exe was built from the earlier release:

* `hlf_Program`: MED's record is 116 bytes, upstream's 124: the same fields
  without `zoneArraySize` and `pBank` (numZones +40, efx_dft_frq +52 in MED).
* `hlf_Zone`: MED's is 3008 bytes with the wave properties inline
  (channels +520, samples +524, channel data +2696: numSamples + 512 floats,
  256 of padding each side); upstream moved them into `hlf_Wave`.

So libmed reads and writes MED's records itself (the layouts recovered from
MED.exe's save/load, 0x415EB0 / 0x415F50) and converts to and from
upstream's objects; the DSP (voices, filters, envelopes, LFOs, FX) is
upstream's. MED also patched CHighLife to mix through its own channels
(CHighLife+372..+392): to be found in 0x40D280..0x41EDE0 before the
adapter is finished. The BSD copy is used, not the GPL-2.0 one: GPL-2.0-only
would not combine with Slint's GPLv3 option.

HighLife derives from the VST 2.4 SDK's AudioEffectX. Steinberg's SDK is
not redistributable (and no longer licensed), so it is not in the tree,
not even from a GitHub mirror: a small shim of our own supplies the
AudioEffect / AudioEffectX / AEffEditor subset HighLife uses (about 45
identifiers), on top of the same AEffect / opcode declarations MED's VST
host uses (`libmed/src/Vst/aeffect.h`). HighLife's own VST-hosting feature
(HighLifeVstHost.cpp) is not built.

## MIDI and audio

* Audio: SDL3 (replaces DirectSound and the WinAmp output plugins). ASIO is
  a possible later Windows-only output.
* MIDI: RtMidi (replaces WinMM). Device mapping (`MidiDevMapDlg`), patch
  names (`Patchnames/*.txt`) and MIDI message editor port unchanged.

## Pipeline (how the port is being done)

1. **Classify** (`analysis/BRIEF_classify.md`): agents name every MED function,
   assign it a module, and record struct offsets and globals →
   `analysis/out/`.
2. **Consolidate**: one symbol map, `libmed/include/med/` core headers with
   the recovered layouts, `sub_XXXXXX` → names in the MED-range text, the
   file layout per module; `docs/PORTING.md` rules.
3. **Port libmed** module by module, against the shared headers; medcli and
   golden checks.
4. **UI**: generate dialogs/menus .slint from the resources; port the
   window/dialog procedures onto Slint/GL module by module.
