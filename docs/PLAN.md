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

### Recording: what the port adds

- Record Stems (Record Song As Sample, `med::StemRecording`, `medcli stems`):
  one pass per track, each to its own file. The other tracks play on into a
  buffer that is dropped (`Mixer::soloChannel`), so their tempo, jump, filter
  and volume commands still count and the files add up to the song
  (`stems_test`). A pass ends where the song would repeat
  (`Player::stopAtRepeat`). Muted and silent tracks are left out; the web
  build downloads one .zip.
- A recording ends at a STOP entry in the playing sequence, as it does at
  command 0FFE; MED went on writing silence.

### File format: what the port adds

- **InstrExt is 28 bytes, not 24.** MED saved an instrument's default rate
  only as the nearest note, so 44100 Hz came back as 44701 (1.4% fast) after
  a save and load. The port adds the exact rate (big-endian Hz) at +24. MED
  steps by the file's entry size, so it skips it and behaves as before. The
  rate is used only when it agrees with the note. Files saved by MED itself
  still load with the note's rate: the original isn't in them.
  Test: `mmdrate`.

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
| MED's six top-level windows (WindowPosition table 0xD59DA0: Main, Track Properties, Sample Editor, MIDI Message Editor, Instrument Pool, Instrument List) and the synth / HighLife editors | **one window with docked panels** (decided): the tracker in the centre; the others are panels shown / hidden by MED's commands and docked (or floating inside the window); dialogs are overlays inside the window, as VT3. Look: VT3's (fluent style, light / dark themes, MSDF tracker colour themes) |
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
revision; MED.exe was built from the earlier release. The BSD copy is used,
not the GPL-2.0 one: GPL-2.0-only would not combine with the port's GPLv3.
The BSD copy's advertising clause needs the exception in
`LICENSE-EXCEPTION.md`, and Slint is used under its royalty-free licence.

**MED's records** (`libmed/src/HighLife/HighLifeCompat.h`, with the evidence
per field). Established from MED's save / load (0x415EB0 / 0x415F50), zone
defaults (0x41AD40), program defaults (0x41B8B0), loaders (0x41B330 mp3 /
wav / raw dispatch, 0x41E750 wav), trigger (0x416490) and voice render
(0x41BD50), matched against upstream's code for the names:

* `hlf_Program`, 116 bytes (upstream 124): version +0, name[32] +4,
  pZones +36, numZones +40, ply_mode +44, efx_dft +48 / frq +52, chorus
  +56..+72, delay +76..+92, reverb +96..+108, efx_rck +112: upstream's fields
  without `zoneArraySize` and `pBank`.
* `hlf_Zone`, 3008 bytes with `hlf_Wave` inline: name[260] +0, path[260]
  +260, num_channels +520, num_samples +524, sample_rate +528,
  sample_reserved +532, mp_num_ticks +536, mp_synchro +540, mp_gain +544,
  mp_pan +548, loop start / end / mode / reserved +552..+564, lo / hi input
  ranges +568 / +1100 (532 bytes each), root / fine / coarse / trigger /
  keycents +1632..+1648, cue_pos[256] +1652, num_cues +2676, res_* +2680..
  +2692, channel pointers +2696, then upstream's parameter block from
  sys_pit_rng (+2700) to efx_rev_lev (+2996) unchanged.
* Each channel: numSamples + 512 floats, samples at +256; the pads are
  **zero** (0x41B750 with mode 0), not anti-denormal noise.

libmed converts MED's records to and from upstream's objects (every MED zone
gets its own `hlf_Wave`); the pointer fields read are written back, so load
-> save of a chunk is byte-identical.

**MED's mix patch** (CHighLife+372..+396, stored by Mixer::mixChannels
0x481A90, read by the block render 0x416850): +372 the mix channel table,
+376 / +384 the channel count, +380 a copy of every channel's outBuffer
pointer, +388 the stereo flag, +392 Mixer+75620 (as HighLife's tempo),
+396 editor open. MED's noteOn (0x416EA0) carries a tag (the track) into
the voice (CHighLifeVoice+72); after rendering each voice into a scratch
buffer, the block render adds it (int32, master volume * 32767, the
channel's pan) straight into the output of the mix channel of that track,
so HighLife instruments go through MED's per-track mixing and effects.
Voices with no channel go to HighLife's own mix, which MED renders through
the program effects but never outputs; processInternal (0x417440) then
clears its float outputs (they only carried a VSTi hosted by HighLife).
MED's voice render also stores (not adds) its output and writes no effect
sends, so the program effects get nothing. noteOff(tag) (0x4171D0) releases
that track's voices. MED bugs kept: +392 becomes 1 (the bpmMode byte) after
any BPM setTempo; a voice that ends inside a block mixes the previous
voice's leftover samples for the rest of it; a mono MP3 loads as a
two-channel sample of half the length.

**Build**: `cmake/HighLifePatch.cmake` stages the engine sources into the
build tree (include paths fixed to forward slashes / real case, the VST DLL
entry points cut, two declarations corrected) and libmed compiles them as
an object library with warnings off. The submodule lacks files its project
lists; libmed reconstructs them in `libmed/src/HighLife`: HighLifeDefines.h
(constants read off MED.exe), sbSoundBuf.h, sbFileName, the hlf_Wave /
Zone / Program / Bank methods (MED's defaults and arithmetic), the wav /
mp3 loaders (ports of MED's; mp3 through `med::Mp3Decoder`), the
windows.h HighLife is built against on every platform
(`compat/win32`, implemented by `HighLifeWin32.cpp`: see below), and
stubs for the VST-host members the engine references. The adapter (`libmed/src/Core/HighLifeInstrument.cpp`)
ports MED's patched noteOn / noteOff / allNotesOff / trigger / render over
upstream's CHighLife members.

Built: voices, filters, envelopes, LFOs, effects, parameters, programs /
zones, raw / wav / mp3 loading, the sfz parser, Akai import, wav export,
and the editor (HighLifeGui.cpp / HighLifeGuiPaint.cpp, unchanged). Not
built: MME audio, mpglib, .ogg (MED had no ogg loader either), and
upstream's HighLifeVstHost.cpp: libmed has its own
(`libmed/src/HighLife/HighLifeVstHost.cpp`), a VST instrument hosted
inside HighLife as a `med::VSTPlugin` (MED's host callback and editor
window; chosen from the VST instruments MED found, or Browse...), played
live (notes from the adapter's noteOn / noteOff, its output through
`hostedPluginActive`), and frozen into zones a zone per editor tick
(upstream's freezer arithmetic, MED's 44100 Hz). Test:
`libmed/tests/highlife_test.cpp`.

The editor (MED's HighLife Editor window) is HighLife's own Win32 GUI, run
on libmed's windows.h: a window is a pixel surface; GDI (bitmaps from
Highlife.rc built in, BitBlt, AlphaBlend, FillRect, InvertRect, SetPixelV,
a rectangular clip), popup menus, cursors and the key state are emulated;
menus, message boxes and file dialogs are the program's
(`med/HighLifeGui.h`). Its modal questions are answered later: the window
message that asked ends, and is delivered again with the answer ready
(`HighLifeWin32.h`). `.hilife` import / export use MED's chunk (the
adapter's MedHighLife overrides getChunk / setChunk), as MED's did. The
app shows the pixels in a GL view (`app/src/instr/HighlifeEditWindow.cpp`,
`app/ui/panels/highlife.slint`).

HighLife derives from the VST 2.4 SDK's AudioEffectX. Steinberg's SDK is
not redistributable (and no longer licensed), so it is not in the tree,
not even from a GitHub mirror: a small shim of our own
(`libmed/src/HighLife/compat/common/public.sdk/source/vst2.x/`) supplies the
AudioEffect / AudioEffectX / AEffEditor subset HighLife uses, on top of the
same AEffect / opcode declarations MED's VST host uses
(`libmed/src/Vst/aeffect.h`).

## The UI as built (first slice, 2026-12-13)

* `tools/gen_ui.py`: MED's MENU resources and toolbars become the main menu
  bar (spliced into `app/ui/main.slint`), `app/ui/generated/toolbars.slint`
  (MED's three toolbars, split where MED embedded a control), the
  `Commands` global (enabled / checkable / checked per MED command id) and
  `app/src/generated/Commands.*` (id <-> state index, every MENU as data
  for panel menu bars and context menus) and `LangStrings.cpp` (MED's
  STRINGTABLE, English / German / French).
* `tools/gen_dialogs.py`: the 55 DIALOG resources (licensing dialogs 182 and
  195 dropped) become `app/ui/generated/dialogs.slint`, laid out where MED
  put each control (dialog units on 7 x 15 base units for the wider UI
  font), with VT3's `Win*` widgets. Each dialog has a global `D<id>`
  holding one `DlgCtrl` per control in template order; events come back
  through `DialogEvents` as Win32 notifications (BN_CLICKED, EN_CHANGE,
  EN_KILLFOCUS for MED's 0x810A commit, CBN_ / LBN_SELCHANGE, LBN_DBLCLK,
  scroll positions). MED's own control classes are `DlgCustom`
  placeholders until their ports replace them.
* `app/src/dialogs/Dialog.h`: `ui::Dialog`, the port of MDialog: OnInit /
  OnCommand / OnScroll / OnText, and the Win32 control calls by MED's control
  id (SetText, SetInt, Check, CheckRadio, Enable, ShowControl, SetRange,
  SetPos, AddString, SetItems, SetCurSel ...). MED's modal run() becomes
  Show() plus an onClosed callback.
* `app/src/Commands.cpp`: the WM_COMMAND switch (OctaMEDWin 0x44B760):
  handlers registered by command id; unported ids say so in the status bar.
  File new / open / save / save as / exit and the transport are in.
* `app/src/MedHost.cpp`: med::Host, every call queued to the UI thread.
* `app/src/editor/`: EditorHost and a first TrackerView (MED's note names
  from g_noteNames 0xD59B10, its cell format "%s %2X%02X%04X", the edit /
  play line centred as MED does, following the audible position).
* Audio: SDL3 float stereo pulled from `Mixer::render`; the sub-song's
  position follows what is heard (EventScheduler).
* `MED [song] [--cfg MED.cfg] [--play] [--dialog id] [--screenshot f.png
  [--frames N | --screenshot-ms T]]`: the last two for checks like VT3's.

Next: the ports of MED's windows and dialogs onto this (ui.* bundles in
analysis/modules), each dialog a `ui::Dialog` subclass, the tracker /
sample editor / synth editor / hex editor as GL views, the panels'
contents, RtMidi behind libmed's MIDI port interfaces.

### The framework the UI modules port onto (2026-12-13)

Before the UI modules were ported in parallel (analysis/BRIEF_ui.md, one
agent per area, each in its own worktree) the app got the pieces every
port needs, so that each part registers itself and no two parts edit the
same file:

* GL widgets in slots (`editor/GlWidget.h`, `editor/Slots.h`): a window MED
  painted with GDI is a GlWidget (Paint on a Canvas with rectangles, lines,
  text and clipping; keys, mouse, wheel, focus) attached to a slot whose
  `GlArea` (ui/glarea.slint) places it in the Slint layout.
* MED's custom window classes in dialogs (`dialogs/CustomControls.h`): the
  generator gives each such control a GL slot; the class's port registers a
  factory; placeholders until then.
* Dialogs: modeless (`SetModal(false)`), docked in a panel (`Embed`, the
  generated `D<id>Body`), Enter/Esc as IDOK/IDCANCEL. No backdrop tint
  behind a modal dialog (Windows had none, and a tint hides the GL views,
  which show through the key colour only where it is exact).
* `ui::MessageBox` (async), `ui::PopupMenu` (MENU resources or built menus),
  `panels::Show/OnShown` (panels in files of their own, app/ui/panels/),
  `MED_UI_STARTUP` hooks, and subscriptions to libmed's host notifications
  (`ui/HostEvents.h`).
* `MED_THIRD_PARTY`: a worktree's build uses the main checkout's
  submodules; Slint prebuilt in `~/build/deps` (`cmake --install` of the
  fetched build).

## MIDI and audio

* Audio: SDL3 (replaces DirectSound and the WinAmp output plugins). ASIO is
  a possible later Windows-only output.
* MIDI: RtMidi (replaces WinMM). Device mapping (`MidiDevMapDlg`), patch
  names (`Patchnames/*.txt`) and MIDI message editor port unchanged.
* MIDI clock in (the port's own: MED only sent clock): `med::MidiSync`,
  config 2713 "Follow MIDI Clock In" (MIDI settings dialog, control 3001
  added by `tools/gen_dialogs.py` PORT_CONTROLS). Start / continue on the
  first clock after them, stop, song position while stopped; the mixer
  times every tick from the clock's rate and phase (a beat = 6 *
  linesPerBeat ticks), allowing for the device latency
  (`AudioDevice::LatencyMs`). `libmed/tests/midisync_test.cpp` checks it in
  real time; `app/tests/midiport_test.cpp` (target `midiport_test`, by
  hand) through a real loopback port such as loopMIDI and the audio
  device. Following opens the MIDI input itself (`openInputForClock`: at
  start-up, on loading a config, on OK in the dialog).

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
