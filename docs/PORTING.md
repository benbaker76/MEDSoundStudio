# Porting MED.exe's decompiled code to C++

The source is `MED Soundstudio/MED.c` (Hex-Rays, MSVC 2005/2008, 32-bit).
The first goal is a **faithful** port: the same song loaded in MED.exe and
in libmed renders and saves the same (docs/PLAN.md, golden checks).
Redesign (one Engine object instead of g_app, cleaner ownership) comes after.

## Inputs

| What | Where |
|---|---|
| A module's code, `sub_XXXXXX` and known globals already renamed, each function headed by its address, proto and summary; the header lists the functions it calls in other modules with their protos | `analysis/modules/<module>.c` |
| Every function: address → name (`uname` is unique; `name` may repeat), module, kind, proto, summary, confidence | `analysis/merged/symbols.json` |
| Struct layouts, all slices' evidence merged by offset (decimal) | `analysis/merged/structs_merged.json`, core ones readable in `analysis/merged/core_structs.txt` |
| Which module owns (declares) each class | `analysis/merged/class_owner.json` |
| Globals | `analysis/merged/globals.json` |
| What the classification agents learned: module ranges, messages, locks, file-format quirks | `analysis/out/notes_*.md` |
| Resources (dialogs, menus, strings, toolbars) | `analysis/resources/{en,de,fr}/` |
| Disassembly with names, for functions Hex-Rays got wrong | `.venv/bin/python -I tools/disasm.py 0xADDR [nbytes]` |
| The whole decompilation, to look anything up | `MED Soundstudio/MED.c` (41 MB: grep it, never read it whole) |

## Layout

libmed (`namespace med`):

| Module | Headers | Sources |
|---|---|---|
| core.song, util | `libmed/include/med/<Class>.h` | `libmed/src/Core/`, `libmed/src/Util/` |
| core.synth, core.mixer, core.player | ″ | `libmed/src/Core/` |
| core.ops | ″ | `libmed/src/Ops/` |
| core.sampleops | ″ | `libmed/src/SampleOps/` |
| io.mmd, io.formats | ″ | `libmed/src/Formats/` |
| io.config | ″ | `libmed/src/Config/` |
| midi | ″ | `libmed/src/Midi/` |
| vst | ″ | `libmed/src/Vst/` |
| audio.backend (what stays in libmed: EventScheduler, render timing) | ″ | `libmed/src/Core/` |

One header per class, named after it (small helper types may share their
user's header). A class is **declared by the module that owns it**
(`class_owner.json`): its header declares every method of the class from
symbols.json, whatever module classified it; each method is **implemented
in the module that classified it** (`Song::loadIffInstrument` is declared
in Song.h, implemented in `src/Formats/`). A module writes only the files it
owns; it includes other modules' headers, and forward-declares what it
needs from a header that does not exist yet.

The core model headers already exist and fix the shared vocabulary:
`med/Song.h` (Song, SubSong, Block, PlaySeq, PlayPosition, Instrument …),
`med/Sample.h`, `med/SynthSound.h`, `med/Errors.h`, `med/Host.h`,
`med/AppState.h`. Their owners may add members and methods, and may correct
a field whose meaning was guessed (the comments say which), but they keep
every existing name and say what they changed in their notes.

## Names

* Classes, methods and members as in symbols.json and the core headers
  (classes PascalCase, methods and members lowerCamelCase). `uname`'s
  `_XXXXXX` suffix only disambiguates: drop it, and overload or choose a
  better name when two functions really differ.
* Every ported function has its address in a comment on the line before it:
  `// 0x43F1A0`. A member keeps its original offset in its comment:
  `int32_t curInstrument = 0;  // +10364`.
* Names from RTTI (Player, Mixer, MDialog, …) are MED's own: keep them.

## Types

| Hex-Rays | C++ |
|---|---|
| `_BYTE`/`char` used as a number, `_WORD`, `_DWORD`, `__int16`, `int` | `uint8_t`/`int8_t`, `uint16_t`/`int16_t`, `uint32_t`/`int32_t`: keep the signedness the code uses |
| `char*` strings, owned `char*` names, `char name[N]` | `std::string` (files truncate to their own lengths) |
| owned `T*`, `std::vector<T*>` of owned objects | `std::unique_ptr<T>`, `std::vector<std::unique_ptr<T>>` |
| `HWND` the engine notifies | `host().notify(...)` / `notifyInstrWindow` (med/Host.h) |
| `CRITICAL_SECTION`, `EnterCriticalSection`/`Leave` | `std::recursive_mutex` + `std::lock_guard` (MED re-enters its locks) |
| `InterlockedIncrement/Decrement` refcounts | `std::shared_ptr` (Sample) or `std::atomic` |
| `boost::any` config values | `std::variant<bool, int, std::string>` |
| `HANDLE` events used as mutexes | `std::mutex` / `std::condition_variable` |
| `GetTickCount`, `timeGetTime`, `QueryPerformanceCounter` | `std::chrono::steady_clock` |
| `float` / `double` / x87 `long double` | keep the type the code computes in: rendering must match MED.exe |

MSVC's debug containers: a `std::vector` took 24 bytes with first/last/end
at +12/+16/+20, so `(*(this+16) - *(this+12)) >> 2` is `size()` of a vector
at `this+0`. `std_vector_*`, `std::_Copy_opt`, `_Iter_cat` etc. calls in the
bundles are STL template code: write the std:: call it stands for.

**Arithmetic must match MED.exe.** Keep integer widths and signedness,
arithmetic `>>` on signed values, truncating division, wrapping casts, and
the float type of each computation; don't "fix" a formula. Where MED's
behaviour looks like a bug, port it, and note it.

## Win32 / Qt in libmed

libmed has no Win32, no Qt, no device and no UI:

* **Messages to windows**: see med/Host.h. The ids stay MED's.
* **Strings**: `loadStr(id)` (sub_4B35A0). **Message boxes**: `host().messageBox`.
* **debugTrace** (0x409EB0): `med::debugTrace` (keep the text).
* **Files**: MFile (io.formats) over `std::filesystem` / `std::fstream`;
  whole-file reads into `std::vector<uint8_t>` are fine.
* **Registry / MED.cfg**: the Config and ConfigRegistry classes (io.config)
  over a settings file beside the program; same keys and value types.
* **Threads and timers**: MED's audio thread, multimedia timer (`fptc`) and
  hidden message window go. The app's SDL3 audio callback pulls rendered
  blocks (`Mixer::fillBuffer` already ran the sequencer inside the render,
  tick-accurately); the EventScheduler's delayed events (audible position,
  MIDI with latency compensation) are delivered by frame time from the
  render instead of by a timer. MIDI out goes to a sink the host provides.
* **DirectSound, WinAmp out*.dll, waveIn recording**: not in libmed. Their
  device-independent parts (format conversion, the record-to-file writer)
  stay; the device code is the app's (SDL3).
* **Qt (VST layer)**: std containers, `std::filesystem`, LoadLibrary /
  dlopen behind a small `SharedLibrary` helper, std::recursive_mutex. The
  VST state blob and the VSTCache keep Qt's QDataStream encoding (big-endian;
  QString = uint32 byte length or 0xFFFFFFFF, UTF-16BE) so existing songs
  and settings load.

## Decompiler traps

* `__usercall` / `__userpurge` with `a1@<ebx>`, `a2@<edi>` arguments are
  usually `__thiscall` with the arguments in `proto`; check with
  tools/disasm.py.
* Wrong imports: `SetCursorPos(hwnd, text)` = MessageBoxA (6 = IDYES, 7 =
  IDNO); `UnhandledExceptionFilter(path)` = FindFirstFileA; in places
  `Sleep` = LoadLibraryA, `SetUnhandledExceptionFilter` = GetProcAddress,
  `SetThreadPriority` = FreeLibrary, `RegQueryInfoKeyW` = RegCreateKeyExA,
  `CreateWindowExA` = GetWindowTextA / DrawTextA, `OleIsCurrentClipboard` =
  FindResourceA (notes_07.md lists where).
* `JUMPOUT`, `__debugbreak`, "positive sp value", truncated bodies, code not
  made into a function (0x42AC00): disassemble and port from the assembly.
* Identical-code folding: one address can serve several classes' methods.

## What is dropped

Armadillo licensing (ALTUSERNAME / USERKEY, the demo save gate: saving is
always allowed), the 0xDD0000 block, debug canaries (0xAA guard bytes),
Qt glue (moc, QApplication bridge), the standalone-exe export's
microplayer.exe (keep the writer, it needs that file).

## Third-party code: adapters, not ports

| In MED.exe | Here |
|---|---|
| discoDSP HighLife OSS (`CHighLife`, 0x40D280..) | `med/HighLife.h` `HighLifeInstrument` adapter over the upstream source; its chunk format (raw HLProgram 116 B / HLZone 3008 B + float sample data) read and written byte for byte |
| mpglib | minimp3 (`third_party/minimp3`, CC0) behind `med/Mp3Decoder.h` |
| minilzo 2.02 | nothing: linked into MED.exe but never called (no caller outside 0x4B25B0..0x4B2FE0) |
| Freeverb (FvComb, FvAllpass, Revmodel) | a clean port (public domain), same tunings |
| Sun G.72x ADPCM | a clean port (public domain), same modes |
| MD5 | any RFC 1321 implementation |
| ASIO SDK | later, Windows-only, in the app |
| VST2 SDK (AEffect, opcodes) | a minimal `aeffect.h`-compatible declaration set in `libmed/src/Vst/` |

## Checks

* libmed builds with `-Wall -Wextra` (GCC, Clang) and MSVC `/W4`, warning-free.
* A module's headers compile on their own: `g++ -std=c++20 -fsyntax-only -Ilibmed/include`.
* `medcli` (load / render / save / dump) against MED.exe's output.
