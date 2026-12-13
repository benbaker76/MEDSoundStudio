// The song model: a module (Song) holds sub-songs, 63 instruments and their
// samples; a sub-song (SubSong) holds blocks (patterns), playing sequences,
// the section sequence, tempo, per-track volume/pan/name, MIDI dumps, the
// play/edit position and the mix groups.
//
// Layouts recovered from MED.exe (analysis/merged/structs_merged.json); each
// member's original offset is in its comment, so a decompiled
// `*(_DWORD *)(song + 10356)` reads as `song->curSubSong`. MSVC's debug
// std::vector took 24 bytes there: a vector "at +X" has first/last/end at
// +X+12/+16/+20 in the decompiled code.
//
// Port-first (docs/PORTING.md): members keep MED's meaning and names; owners
// are std::unique_ptr, MED's char* / char[] names are std::string (the file
// formats truncate to their own lengths), CRITICAL_SECTIONs are
// std::recursive_mutex. Each method carries its MED.exe address; where the
// name differs from analysis/merged/symbols.json the comment gives the
// symbols.json name.
//
// Window notifications in these methods (SendMessageA(mainWnd, 0x81xx),
// the instrument windows at Song+10376..+10384, DialogManager::refreshControl)
// go through med/Host.h.
#pragma once

#include "med/Sample.h"
#include "med/SynthSound.h"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace med {

class Song;
class SubSong;
class MixGroupList;    // core.mixer (med/MixGroup.h)
class FXPlugin;        // vst (med/FXEngine.h)
class HighLifeInstrument;  // adapter over discoDSP HighLife (med/HighLife.h)
class MFile;           // io.formats (med/MFile.h): MED's MFile / FileReader

constexpr int MaxInstruments = 63;
constexpr int MaxTracks = 64;
constexpr int MaxBlockLines = 9999;
constexpr int MaxMidiCmd3x = 15;      // user MIDI controller commands 0x31..0x3F

// ---------------------------------------------------------------------------
// Block (pattern), 24 bytes in MED.exe. Cells are indexed
// [line * numTracks + track]. Note cells are {note, instrument}; command
// pages hold {cmd, arg1, arg2, pad} cells. Block::copyArea (0x442E70) is the
// core of every edit operation. MED's "Range" (ProgKeys, clipboard) is a
// Block too (same ctor 0x4339C0 / dtor 0x433B30).
struct NoteCell {
    uint8_t note = 0;
    uint8_t instr = 0;
};
struct CmdCell {
    uint8_t cmd = 0;
    uint8_t arg1 = 0;
    uint8_t arg2 = 0;
    uint8_t pad = 0;

    uint8_t getCmd() const { return cmd; }                       // 0x442C00
    uint8_t getParam2() const { return arg2; }                   // 0x442C30
    void setCmd(uint8_t c) { cmd = c; }                          // 0x442C40
    void set(uint8_t c, uint8_t p1) { cmd = c; arg1 = p1; }      // 0x442C50
    void set(uint8_t c, uint8_t p1, uint8_t p2) { cmd = c; arg1 = p1; arg2 = p2; }  // 0x442C60
    void setParam1(uint8_t v) { arg1 = v; }                      // 0x442C80
    void setParam2(uint8_t v) { arg2 = v; }                      // 0x442C90
};

class Block {
public:
    std::vector<NoteCell> notes;                 // +0
    std::vector<std::vector<CmdCell>> cmdPages;  // +4  (numCmdPages pages)
    int32_t numLines = 64;                       // +8  1..9999
    int32_t numTracks = 4;                       // +12 1..64
    int32_t numCmdPages = 1;                     // +16
    std::string name;                            // +20

    NoteCell& note(int line, int track) { return notes[size_t(line) * numTracks + track]; }
    CmdCell& cmd(int page, int line, int track) { return cmdPages[page][size_t(line) * numTracks + track]; }

    // 0x4339C0 (loc_, not a function in IDA): zeroed cells.
    Block(int lines, int tracks, int cmdPages);
    // 0x433B30 freeData: the vectors' destructors.
    ~Block() = default;

    // 0x433B80: owned name, then host().notify(MainMsg::StatusRefresh).
    void setName(const std::string& name);
    // 0x433E70: the cell's instrument, else the nearest non-zero one above it in the track, else 0.
    int effectiveInstr(int line, int track) const;
    // 0x433EB0: frees extra pages / adds zeroed ones; the swap is done under app().songLock.
    void setNumCmdPages(int n);
    // 0x433BD0 (loc_, not in symbols.json; Armadillo nanomites inside): new
    // zeroed cells, the overlap copied; 0 keeps that dimension; swapped in
    // under app().songLock, then the current sub-song's and the player's
    // positions are validated (0x4B3810). (Declared by core-ops' request.)
    void resize(int lines, int tracks);

    // core.ops (libmed/src/Ops/). flags: 1 all pages, 2 cut source, 4 skip
    // notes, 8 skip cmds, 0x10 per-track paste; negative counts copy backwards.
    // 0x442E70
    static void copyArea(Block* src, int srcLine, int srcTrack, Block* dst, int dstLine, int dstTrack,
                         int lines, int tracks, unsigned flags);
    // 0x4432D0: clipped rectangle into a new Block (src's pages when flags & 1).
    static std::unique_ptr<Block> extractArea(Block* src, int line, int lines, int track, int tracks, unsigned flags);
    // 0x4433B0
    static void pasteArea(Block* src, Block* dst, int dstLine, int dstTrack, unsigned flags);

    // io.formats (SMF import): every note byte = 0x81 (temporary "unused" marker).
    // 0x4A1F00
    void markAllEmpty();
};
using Range = Block;

// ---------------------------------------------------------------------------
// Playing sequence: 56 bytes. Entry {value, type}: type <= 0 plays block
// `value`; 1 STOP; 2 POSJUMP to position `value`; other > 0 types are
// commands handed to the sequencer's filter (PlayPosition::seekPlaySeqPos
// 0x43FE10 / advanceLine 0x43FF50).
struct PlaySeqEntry {
    int32_t value = 0;                           // +0
    int32_t type = 0;                            // +4
};

class PlaySeq {
public:
    std::vector<std::unique_ptr<PlaySeqEntry>> entries;  // +0
    std::string name;                            // +24 (32 chars in files)

    // 0x434DC0: strncpy 31 chars, refreshControl(1088).
    void setName(const std::string& name);
};

// ---------------------------------------------------------------------------
// Tempo, at SubSong+96 (the Mixer's TempoInfo: Mixer::setTempo 0x47FBA0
// takes a pointer to it). One line lasts 60,000,000 / (tempo * linesPerBeat)
// us in BPM mode. 0x436960 is the default ctor (the member initialisers).
struct TempoSettings {
    uint16_t tempo = 125;                        // +0 (SubSong+96)  1..240
    uint16_t ticksPerLine = 6;                   // +2 (+98)  1..32
    uint16_t linesPerBeat = 4;                   // +4 (+100) 1..32
    uint8_t bpmMode = 1;                         // +6 (+102)
};

// ---------------------------------------------------------------------------
// The play / edit position of a sub-song, 56 bytes at SubSong+5464, behind
// its own CRITICAL_SECTION: the UI thread reads it while the player thread
// writes it (Hex-Rays shows the fields as lpCriticalSection[1].LockCount
// etc.: [1].LockCount +28, .RecursionCount +32, .OwningThread +36,
// .LockSemaphore +40, .SpinCount +44, [2].LockCount +52). The player keeps
// its own copy (Player+87968) and the EventScheduler posts the audible one
// back. symbols.json calls it SongPosition in its protos.
// Every setter locks, stores, then validate()s.
struct PlayPositionData;
using PlaySeqFilter = bool (*)(PlaySeqEntry*);

class PlayPosition {
public:
    mutable std::recursive_mutex lock;           // +0  (+5464)
    bool flag = false;                           // +24 (+5488)
    int32_t block = 0;                           // +28 (+5492)
    int32_t line = 0;                            // +32 (+5496)
    int32_t playSeq = 0;                         // +36 (+5500) current playing sequence
    int32_t sectionPos = 0;                      // +40 (+5504) position in the section sequence
    int32_t playSeqPos = 0;                      // +44 (+5508) position in the playing sequence
    int32_t blockOnly = 0;                       // +48 (+5512) nonzero: line wrap does not advance the playseq
    SubSong* subSong = nullptr;                  // +52 (+5516)

    // 0x434960 (core.player): InitializeCriticalSection, fields zero.
    PlayPosition() = default;
    // 0x434990 (core.player): copies +24..+52 under both locks.
    PlayPosition(const PlayPosition& o);
    // 0x434A00 (core.player): DeleteCriticalSection.
    ~PlayPosition() = default;
    // 0x440240: copies +24..+52 under both locks, then validate().
    PlayPosition& operator=(const PlayPosition& o);

    // 0x433610 (core.player, symbols: field44)
    int getPlaySeqPos() const;
    // 0x433630 (core.player, symbols: field40)
    int getSectionPos() const;

    // 0x43F870: clamps section / playseq / playseq pos / block / line to subSong's containers.
    void validate();
    // 0x43F930
    void setBlock(int block);
    // 0x43F9A0: block, line 0.
    void setBlockAtTop(int block);
    // 0x43FA10
    void setLine(int line);
    // 0x43FA80
    void setBlockAndLine(int block, int line);
    // 0x43FAF0
    void setPlaySeq(int idx);
    // 0x43FB60
    void setPlaySeqPos(int pos);
    // 0x43FBD0
    void setSectionPos(int pos);
    // 0x43FC40: sets each argument that is >= 0.
    void set(int section, int playSeq, int playSeqPos, int block, int line);
    // 0x43FCE0: line = (line + n) % numLines of the current block.
    void addLines(int n);
    // 0x43FD70: line -= n, wrapping to the block's end.
    void subLines(int n);
    // 0x440120: 0 song start, 1 section start, 2 first block, 3 prev block,
    // 4 next block, 5 last block, 6 line 0, 8 line+1, 9 line-1.
    void command(int cmd);

    // core.player (libmed/src/Core/):
    // 0x43FE10: walk the playseq from pos (end -> next section, wraps at most
    // 4 times; type 2 jumps, at most 10; other commands go to filter).
    void seekPlaySeqPos(int pos, PlaySeqFilter filter);
    // 0x43FF50: ++line; at the block's end line 0 and, unless blockOnly, seekPlaySeqPos(playSeqPos + 1).
    void advanceLine(PlaySeqFilter filter);
    // 0x4400A0: unless blockOnly seekPlaySeqPos(pos); line 0.
    void restartAt(int playSeqPos, PlaySeqFilter filter);
    // 0x43FFF0 (code not made into a function, not in symbols.json): unless
    // blockOnly seekPlaySeqPos(playSeqPos + 1, filter); line = line arg, 0
    // if >= the block's lines (doTick's jump command).
    void nextPlaySeqPosAtLine(int line, PlaySeqFilter filter);

    // 0x48FE20 (symbols: assign): block/line/playSeq/sectionPos/playSeqPos from d, then validate().
    void assignFrom(const PlayPositionData& d);
};

// A lock-free copy of a PlayPosition's six position dwords (+28..+52), 24
// bytes: what the EventScheduler carries.
struct PlayPositionData {
    int32_t block = 0;                           // +0
    int32_t line = 0;                            // +4
    int32_t playSeq = 0;                         // +8
    int32_t sectionPos = 0;                      // +12
    int32_t playSeqPos = 0;                      // +16
    SubSong* subSong = nullptr;                  // +20

    // 0x48FDC0 (symbols: PlayPosition::field20)
    SubSong* getSubSong() const { return subSong; }
    // 0x48FDD0 (symbols: PlayPosition::snapshotFrom): copy under p's lock.
    void snapshotFrom(const PlayPosition& p);
};

// ---------------------------------------------------------------------------
// User MIDI controller command 0x31..0x3F, SubSong+5884 + 8 * (cmd - 0x31).
struct MidiCmdDef {
    int32_t number = 0;
    int32_t type = 0;                            // 0..8
};

// A MIDI (SysEx) message dump, 36 bytes (MED's SyncByteBuffer, the MIDI
// message editor's MidiDump): played by the 0x20 command, edited in the
// MIDI message editor. MED's {data +0, size +4, capacity +8} buffer is the
// vector; the name is char[21] at +12 (20 chars in .ommsg / MMD files).
// The SyncByteBuffer methods are util's (libmed/src/Util/), the file
// methods io.formats'.
struct MidiDump {
    std::vector<uint8_t> data;                   // +0 data, +4 size, +8 capacity
    std::string name;                            // +12 char[21]
    // MED guarded the buffer with an event handle (+32) used as a mutex.
    mutable std::mutex lock;

    MidiDump() = default;
    // 0x4384E0 SyncByteBuffer::SyncByteBuffer
    explicit MidiDump(uint32_t initialSize);

    // 0x436A10 (locked)
    void clear();
    // 0x436A60: grow capacity to n (OM_Error_Nomem), zero bytes past size.
    void reserve(uint32_t n);
    // 0x436B40
    void resize(uint32_t n);
    // 0x436BB0: idx == size appends one byte.
    void setByte(uint32_t idx, uint8_t v);
    // 0x436C40
    void append(int len, const void* src);
    // 0x436CD0: count zero bytes at pos, tail moved up.
    void insertZeros(int pos, int count);

    // io.formats:
    // 0x4A82F0: .ommsg ('MDU0', 'NAME' 20 bytes, 'DATA'), or raw .syx bytes.
    void saveToFile(const std::string& path, bool raw) const;
    // 0x4A83D0: .ommsg chunks (DATA <= 1 MB, NAME <= 20), else the whole file as raw SysEx.
    void loadFromFile(const std::string& path);
};
using SyncByteBuffer = MidiDump;

// ---------------------------------------------------------------------------
// SubSong, 6008 bytes.
class SubSong {
public:
    std::vector<std::unique_ptr<Block>> blocks;          // +0
    std::vector<std::unique_ptr<PlaySeq>> playSeqs;      // +24
    // +48: section sequence. MED held owned SectionEntry* (a boxed int:
    // the playseq index); here the ints themselves.
    std::vector<int32_t> sections;
    std::vector<void*> unknown72;                        // +72 owned, plain delete of elements (unidentified)
    TempoSettings tempo;                                 // +96
    int16_t playTranspose = 0;                           // +104
    int32_t numTracks = 4;                               // +108 1..64
    int16_t masterVolume = 100;                          // +112 percent, 1..800
    std::array<uint8_t, MaxTracks> trackVolume{};        // +114 0..64 (default 64)
    std::array<int8_t, MaxTracks> trackPan{};            // +178 -16..16
    std::array<std::string, MaxTracks> trackName;        // +242 char[64][81]
    uint16_t songVolume = 64;                            // +5426 1..64
    // +5428 (MMD2song flags3 on save): 0x02 slide/Amiga mode, 0x04 stereo
    // mix, 0x08 free pan / volume mode, 0x10 GM / send MMC (writes output
    // port 254 = default in InstrExt) (default 4).
    uint8_t flags = 4;
    std::string name;                                    // +5432 (default language string 364)
    std::vector<std::unique_ptr<MidiDump>> midiDumps;    // +5436
    int32_t curMidiDump = 0;                             // +5460
    PlayPosition position;                               // +5464
    bool followFlag = false;                             // +5520 (timing sync / follow playback)
    std::unique_ptr<MixGroupList> mixGroups;             // +5524 (360-byte MixGroupList, embedded; current index +5880)
    std::array<MidiCmdDef, MaxMidiCmd3x> midiCmd3x{};    // +5884
    int32_t unk6004 = 0;                                 // +6004

    // 0x441DA0: defaults above; unless empty, one 64x4 block, PlaySeq {0,0}, section 0.
    explicit SubSong(bool empty = false);
    // 0x441C40
    ~SubSong();
    SubSong(const SubSong&) = delete;
    SubSong& operator=(const SubSong&) = delete;

    // 0x433660 (symbols: playStateLock)
    PlayPosition& playState() { return position; }

    // Trivial getters MED's control bindings used (they read the raw words).
    uint16_t getTempo() const { return tempo.tempo; }                 // 0x458100 (getWord96)
    uint16_t getTicksPerLine() const { return tempo.ticksPerLine; }   // 0x44E400 (getWord98)
    uint16_t getLinesPerBeat() const { return tempo.linesPerBeat; }   // 0x458110 (getWord100)
    int16_t getPlayTranspose() const { return playTranspose; }        // 0x4550B0 (getWord104)
    int16_t getNumTracksWord() const { return int16_t(numTracks); }   // 0x455010 (getWord108)
    int16_t getMasterVolume() const { return masterVolume; }          // 0x455060 / 0x4550C0 (getWord112)
    uint16_t getSongVolume() const { return songVolume; }             // 0x4550D0 (getWord5426)
    int currentMidiDumpIndex() const { return curMidiDump; }          // 0x4A7E30
    bool getFlag5520() const { return followFlag; }                   // 0x4A9DB0
    void setTimingSync(bool v) { followFlag = v; }                    // 0x48FDA0

    // 0x434AF0: owned name, notify(TitleChanged), refreshControl 1055/1333/1332.
    void setName(const std::string& name);
    // 0x434AB0 (symbols: Instrument::setMidiByte102): bpmMode, Mixer::setTempo, refreshControl(1235).
    void setBpmMode(uint8_t on);
    // 0x434B80: flags bit 0x10, then MidiOut::sendGMSystemOn / sendGMSystemOff (symbols: sendMMCPlay / sendMMCStop).
    void setFlag10(bool on);
    // 0x434BD0: flags bit 0x08, then Player::updateMasterVolume.
    void setFlag8(bool on);
    // 0x434C10: strncpy 80 chars, notify(TrackHeader, track).
    void setTrackName(int track, const std::string& name);
    // 0x434C60 (symbols: refreshUndoState): refreshes, clamps mixGroups' current index.
    void onPlaySeqListChanged();
    // 0x434CE0: notify(TrackProps, 0, track) off the UI thread, else the track window directly.
    void setTrackVolume(int track, uint8_t vol);
    // 0x434D50
    void setTrackPan(int track, int8_t pan);
    // 0x437450: clamps 1..240, Mixer::setTempo, refreshControl(1237).
    void setTempo(uint16_t bpm);
    // 0x4374A0: clamps 1..32, refreshControl(1343).
    void setTicksPerLine(uint16_t v);
    // 0x4374E0: clamps 1..32, Mixer::setTempo, refreshControl(1239).
    void setLinesPerBeat(uint8_t v);
    // 0x437540: Player::stop, clamps 1..64.
    void setNumTracks(unsigned n);
    // 0x437590: clamps 1..800, Player::updateMasterVolume.
    void setMasterVolume(int16_t v);
    // 0x4375D0: clamps 1..64.
    void setSongVolume(uint8_t v);

    // 0x438520 (symbols: setCurrentMidiMessage): idx < midiDumps.size().
    void setCurrentMidiMessage(unsigned idx);
    // 0x43C350: under app().songLock.
    void deleteMidiMessage(unsigned idx);
    // 0x440D10: under app().songLock.
    void insertMidiMessage(std::unique_ptr<MidiDump> m, int idx);
    // 0x441AD0
    void appendMidiMessage(std::unique_ptr<MidiDump> m);
    // 0x4A7E10 (symbols: insertMidiDump): at curMidiDump.
    void insertMidiDumpAtCurrent(std::unique_ptr<MidiDump> d);

    // 0x43E440: remove ps from playSeqs and delete it.
    void destroyPlaySeq(PlaySeq* ps);
    // 0x43EFD0: playSeqs[position.playSeq] (read locked) or null.
    PlaySeq* getCurrentPlaySeq();
    // 0x4405F0: section entries >= idx are incremented; validate; notify(RefreshPosition).
    void insertPlaySeq(std::unique_ptr<PlaySeq> ps, unsigned idx);
    // 0x4406A0: refused while only one is left.
    void deletePlaySeq(unsigned idx);
    // 0x441660
    void appendPlaySeq(std::unique_ptr<PlaySeq> ps);
    // 0x4407F0
    void insertPlaySeqEntry(std::unique_ptr<PlaySeqEntry> e, unsigned pseq, unsigned pos);
    // 0x441760
    void appendPlaySeqEntry(std::unique_ptr<PlaySeqEntry> e, unsigned pseq);
    // 0x440970: refused while only one entry is left.
    void deletePlaySeqEntry(unsigned pseq, unsigned pos);
    // 0x48CAA0 (symbols: fn_48CAA0): appendPlaySeqEntry(e, position.playSeq).
    void appendPlaySeqEntryToCurrent(std::unique_ptr<PlaySeqEntry> e);
    // 0x48CAE0 (symbols: fn_48CAE0): deletePlaySeqEntry(position.playSeq, pos).
    void deletePlaySeqEntryFromCurrent(unsigned pos);

    // 0x440930
    void insertSection(int32_t playSeq, int idx);
    // 0x4417E0
    void appendSection(int32_t playSeq);
    // 0x440AC0: refused while only one is left.
    void deleteSection(unsigned idx);
    // 0x4416A0: sectionPos 0, sections = {0}.
    void resetSections();

    // 0x440BB0: renumbers block entries (type <= 0) with value >= idx; notify(SongChanged).
    void insertBlock(std::unique_ptr<Block> b, unsigned idx);
    // 0x441820
    void appendBlock(std::unique_ptr<Block> b);
    // 0x441850: refused (string 296) while only one is left; removes / renumbers playseq entries.
    void deleteBlock(unsigned idx);

    // 0x440900
    void validatePosition();
    // 0x440910
    void setPosition(const PlayPosition& p);
    // 0x440920
    void positionCommand(int cmd);
    // 0x442CA0 (locked)
    int getCurrentBlockIndex() const;
    // 0x442CD0 (locked)
    int getCurrentLine() const;
    // 0x444EE0: blocks[position.block] or null.
    Block* getCurrentBlock();

    // 0x440DA0: lines of every block played through sections -> playseqs -> entries.
    unsigned getTotalLines() const;
    // 0x49F590: max Block::numTracks.
    int maxNumTracks() const;

    // 0x46BA90 / 0x46BBE0 (symbols: convertSubSongDefaults / convertOldInstrument)
    // are io.mmd's ScanSongConvertToMixMode / ScanSongConvertTempo::beginSubSong.
};

// ---------------------------------------------------------------------------
// Instrument, 160 bytes, inline in Song (Song+24 + 160 * i).
enum class InstrumentType : int32_t {
    Sample = 0,     // sample instrument (empty when its Song::samples entry has no data)
    Midi = 1,
    Synth = 2,      // synth or hybrid: SynthSound at +148 (MMD file types -1 / -2)
    HighLife = 3,   // embedded discoDSP HighLife at +4 (MMD file type -3, 'HILI' chunk)
    Vst = 4,        // VST instrument through the FXEngine at +8 (MMD file type -4, 'VSTi')
};

// Instrument::flags (+152).
enum InstrumentFlags : uint32_t {
    InstrFlagExtPreset = 0x02,      // InstrExt instr_flags SSFLG_EXTPSET (long MIDI preset), kept as read
    InstrFlagDisabled = 0x04,       // InstrExt instr_flags SSFLG_DISABLED (the player skips the instrument)
    InstrFlagNoMidiNoteOff = 0x10,  // InstrExt suppress_midi_off
};

class Instrument {
public:
    int32_t uniqueId = 0;                          // +0   g_nextInstrumentId++
    std::unique_ptr<HighLifeInstrument> highLife;  // +4   type HighLife (0x1007B8-byte CHighLife)
    FXPlugin* vstPlugin = nullptr;                 // +8   type Vst; created/deleted through the FXEngine
    bool vstRateBlockValid = false;                // +12
    bool vstResumed = false;                       // +16
    int32_t vstBlockSize = 0;                      // +20
    int32_t vstSampleRate = 0;                     // +24
    std::vector<char> pluginState;                 // +28  raw plugin state kept when the plugin is unavailable
    InstrumentType type = InstrumentType::Sample;  // +52
    Song* owner = nullptr;                         // +56
    std::string name;                              // +60  char[44] (40 chars in MMD InstrInfo)
    int32_t volume = 127;                          // +104 0..127
    int16_t transpose = 0;                         // +108
    int16_t fineTune = 0;                          // +110 -8..7
    uint16_t hold = 0;                             // +112 InstrExt hold (0..128)
    uint16_t decay = 0;                            // +114 InstrExt decay (0..128)
    // MIDI settings, settled against the MMD load/save (io.mmd 0x46C6E0,
    // 0x49E460, 0x4A08F0) and PatchNames::patchName(port +136, channel
    // +116, bank +124, preset +120 - 1) in autoNameFromPatch (0x454250).
    int32_t midiChannel = 0;                       // +116 MIDI out channel 1..16, 0 = not MIDI (MMD0sample.midich; setMidiChannel 0x437280)
    int32_t midiProgram = 0;                       // +120 preset 1-based, 0 none (MMD0sample.midipreset, InstrExt long_midi_preset)
    int32_t midiBank = 0;                          // +124 bank (InstrExt +20, LE32)
    uint8_t unk128 = 0;                            // +128 copied / cleared only; meaning unknown
    int32_t index = 0;                             // +132 slot in the song
    int32_t outputPort = 0;                        // +136 MIDI out port (InstrExt output_port; 254 in files = default port, cfg 2700)
    int32_t midiInChannel = 0;                     // +140 MIDI in channel routed to this instrument, 0 any (findInstrumentForMidiChannel 0x46F7F0; not saved in MMD)
    int32_t defaultFreq = 0;                       // +144 Hz, 0 = default (22050 for playback)
    std::unique_ptr<SynthSound> synth;             // +148 type Synth
    uint32_t flags = 0;                            // +152 InstrumentFlags
    int32_t vstProgram = 0;                        // +156 (or mix group / plugin index for type Vst)

    // 0x43E560: new uniqueId, fields zero, volume 127.
    Instrument();
    // 0x43E5F0: new uniqueId; deep copy of synth, highLife (getChunk/setChunk), VST plugin (recreated
    // through the FXEngine, state chunk transfer, or the raw pluginState when unavailable).
    Instrument(const Instrument& o);
    // 0x43F240
    Instrument& operator=(const Instrument& o);
    // 0x4415F0: clear().
    ~Instrument();
    // 0x437390: +104..+152, name, highLife and vstPlugin pointers (not +124/+128/+140).
    bool operator==(const Instrument& o) const;

    void setOwner(Song* s) { owner = s; }                         // 0x433460
    void setIndex(int i) { index = i; }                           // 0x4334C0
    void setTypeRaw(InstrumentType t) { type = t; }               // 0x4335A0 (symbols: setType_4335A0)
    int16_t getFineTune() const { return fineTune; }              // 0x436950
    int getDefaultFreq() const { return defaultFreq; }            // 0x4345A0 (symbols: defaultFreq)
    int playFreq() const { return defaultFreq ? defaultFreq : 22050; }  // 0x4345B0
    SynthSound* getSynthSound() const { return synth.get(); }     // 0x463200

    // 0x43F620: creates / destroys the SynthSound, HighLife instance, VST plugin for the type.
    void setType(InstrumentType type);
    // 0x43F750: deletes synth / highLife / VST plugin, pluginState cleared, type 0, name "",
    // volume 127, all other parameters 0.
    void clear();
    // 0x4348A0 (symbols: junk_4348A0; Armadillo int3 inside, disassemble from 0x4348A6):
    // refreshes the instrument controls (0x416, 0x40F, list D4FB58) and
    // notifies InstrumentChanged(index).
    void refresh();
    // 0x4344C0: 40 chars; refreshControl(1001); notify(InstrumentChanged, index).
    void setName(const std::string& name);
    // 0x434520: Mixer::freqToNote(defaultFreq): the InstrExt default_pitch note (0 none).
    uint8_t checkFreq() const;
    // 0x434540: refreshControl(1218), instrument window 0x507.
    void setDefaultFreq(int hz);
    // 0x437220: note 0 -> 0, else the mixer's frequency table [fineTune][note - 1].
    void setDefaultPitchFromNote(uint8_t note);
    // 0x437120: clamps to 127.
    void setVolume(unsigned v);
    // 0x437180: clamps -128..127.
    void setTranspose(int16_t t);
    // 0x4371D0: clamps -8..7.
    void setFineTune(int16_t ft);
    // 0x437280: refresh() when switching between MIDI and not; MidiOut::openUsedDevices (string 298 on failure).
    void setMidiChannel(int ch);
    // 0x4347D0 (symbols: set120 / setField120): refreshControl 1035, 1039.
    void setMidiPreset(int preset);
    // 0x434830 (symbols: set124 / setField124): refreshControl 1042, 1046.
    void setMidiBank(int bank);
    // 0x4346C0 (symbols: setOutputChannel): port >= 256 -> cfg 2701; MidiOut::openUsedDevices.
    void setOutputPort(unsigned port);
    // 0x454250: cfg 2705 set and a preset: the PatchNames name becomes the instrument's.
    void autoNameFromPatch();
    // 0x434920: owner->samples[index]; null for MIDI or unowned instruments (debugTrace).
    Sample* sample() const;
    // 0x466350: type Synth when s, else Sample.
    void setSynthSound(std::unique_ptr<SynthSound> s);
};

// ---------------------------------------------------------------------------
// Song (MED's module), 10388 bytes.
class Song {
public:
    std::vector<std::unique_ptr<SubSong>> subSongs;      // +0
    std::array<Instrument, MaxInstruments> instruments;  // +24
    std::array<std::unique_ptr<Sample>, MaxInstruments> samples;  // +10104 per instrument
    SubSong* curSubSong = nullptr;                       // +10356
    int32_t curSubSongIndex = 0;                         // +10360
    int32_t curInstrument = 0;                           // +10364
    std::string name;                                    // +10368 (char*, "" when null)
    std::string annotation;                              // +10372 (char*, "" when null)
    // +10376 / +10380 / +10384 were HWNDs MED notified directly (sample
    // editor 0x500..0x502/0x508, synth editor 0x500, instrument list 0x8100).
    // Those notifications go through the host (med/Host.h) instead.

    // 0x442640 (loc_, Armadillo int3 inside: disassemble): instruments owned /
    // indexed; unless empty, one default sub-song (appendSubSong). The song
    // loader passes true, File/New false.
    explicit Song(bool empty = false);
    // Inlined in MED (0x4425D0 destroys the sub-songs).
    ~Song();
    Song(const Song&) = delete;
    Song& operator=(const Song&) = delete;

    // 0x41F930: null for idx >= 63.
    Instrument* instrument(unsigned idx);
    // 0x48CA90 (symbols: Song::instruments)
    Instrument* instrumentsBase() { return instruments.data(); }
    // 0x433680
    Sample* sample(int idx) const { return samples[size_t(idx)].get(); }
    // 0x433690 (symbols: field10364)
    int getCurrentInstrument() const { return curInstrument; }
    // 0x442D00
    SubSong* getCurrentSubSong() const { return curSubSong; }
    // 0x48CB20
    int getCurrentSubSongIndex() const { return curSubSongIndex; }
    // 0x453260 (symbols: getString10368)
    const std::string& getName() const { return name; }
    // 0x453240 (symbols: getString10372)
    const std::string& getAnnotation() const { return annotation; }

    // 0x434E00
    Instrument* findInstrumentBySample(const Sample* s);
    // 0x436DB0: Instrument::refresh, instrument windows SelectInstrument / Refresh.
    void setCurrentInstrument(int idx);
    // 0x436E20
    void refreshCurrentInstrument();
    // 0x436E30: replaces (and releases) samples[idx]; refresh if current.
    void setInstrumentSample(int idx, std::unique_ptr<Sample> s);
    // 0x436FB0: as setInstrumentSample, then SampleEditor SampleReplaced.
    void replaceInstrumentSample(int idx, std::unique_ptr<Sample> s);
    // 0x437030
    void removeInstrumentSample(int idx);
    // 0x436ED0: the highest slot with a type or a sample.
    void selectLastUsedInstrument();
    // 0x436F10: despite the symbols.json name, selects the nearest EMPTY
    // slot below the current one (type Sample, no sample), as MED does.
    void selectPrevUsedInstrument();
    // 0x436F60: the nearest empty slot above the current one (up to 62).
    void selectNextUsedInstrument();
    // 0x4370A0: curSubSong->onPlaySeqListChanged, reselect, InstrumentChanged x63, InstrumentsChanged.
    void refreshAllInstruments();
    // 0x4531E0: samples[curInstrument].
    Sample* getCurrentSample();

    // 0x438560: detach, loop start (keepEnd: end kept, else length kept, clipped); LoopChanged.
    void setSampleLoopStart(unsigned instr, int start, bool keepEnd);
    // 0x438690: loopEnd = loopStart + len.
    void setSampleLoopLength(unsigned instr, int len);
    // 0x4387A0
    void setSampleLoop(unsigned instr, int start, int len, bool enabled);
    // 0x453270 (symbols: opOnCurrentInstr)
    void setCurrentSampleLoopStart(int start, bool keepEnd);
    // 0x453290 (symbols: opOnCurrentInstr2)
    void setCurrentSampleLoopLength(int len);

    // 0x441380: removeInstrumentSample, Instrument::clear, refreshAllInstruments.
    void deleteInstrument(int idx);
    // 0x4413B0: ScanInstrsUsed; ask: confirm once (strings 284/392, No aborts).
    void removeUnusedInstruments(bool ask);
    // 0x4414A0: used instruments to the lowest slots, ScanMapInstruments remap.
    void compactInstruments();

    // 0x43F1A0: stops editing/recording and the player, clamps, refreshAllInstruments, notify.
    void setCurrentSubSong(int index);
    // 0x4423D0 (loc_, not a function in IDA; nanomite-damaged): removes ss
    // from subSongs and deletes it; the current sub-song index follows
    // (setCurrentSubSong when the current one went). refreshControl(1333),
    // notify(StatusRefresh).
    void deleteSubSong(SubSong* ss);
    // 0x4424D0 (symbols: selectSubSongByIndex; the sequence dialog's delete,
    // only called with more than one sub-song): deleteSubSong(subSongs[idx] or null).
    void deleteSubSongByIndex(unsigned idx);
    // 0x4421E0: refreshControl(1333), notify(StatusRefresh).
    void insertSubSong(unsigned idx, bool empty);
    // 0x4422C0: becomes current when there was none.
    void appendSubSong(bool empty);
    // 0x442890: src's first sub-song replaces the current one; src's
    // instruments merged (identical Instrument / SampleData reused).
    // MED deleted src at the end; here it is consumed.
    void mergeSubSongFromSong(std::unique_ptr<Song> src);

    // 0x440E80
    int getTotalLines() const;
    // 0x440F00: lines before the current position plus the current line.
    int getCurrentAbsoluteLine() const;
    // 0x4410A0
    void setCurrentAbsoluteLine(int line);
    // 0x441B40: sum of (60000000 / (LPB * tempo)) * totalLines (int arithmetic).
    int getDurationMicros() const;

    // --- io.formats (libmed/src/Formats/) ---------------------------------
    // Sample export, format 0 WAV, 1 AIFF, 2 MAUD, 3 8SVX, 4 RAW unsigned, 5 RAW signed.
    // 0x463C80
    bool saveSample(unsigned instr, const std::string& path, int format);
    // 0x463480
    bool saveSampleWav(unsigned instr, MFile& f);
    // 0x463610
    bool saveSampleAiff(unsigned instr, MFile& f);
    // 0x4638C0
    bool saveSampleMaud(unsigned instr, MFile& f);
    // 0x463A30
    bool saveSample8svx(unsigned instr, MFile& f);
    // 0x463BD0: 16-bit "Raw16Bit" header + BE words; 8-bit raw (XOR 0x80 when unsignedFmt).
    bool saveSampleRaw(int instr, MFile& f, bool unsignedFmt);
    // 0x463D90 (symbols: saveSynthPluginChunk): HighLife chunk, 'HILI' tag (file) or size (MMD), word -3.
    bool saveHighLifeInstrument(MFile& f, unsigned instr, bool embedded);
    // 0x465D10: MMD SynthInstr ("MSH\0" in file mode, length 272 in MMD), type -1 / -2.
    void writeSynthInstr(MFile& f, unsigned instr, bool forMmd);
    // 0x465FF0
    bool saveSynthInstrFile(unsigned instr, const std::string& path);
    // 0x4663C0: 'VSTi' tag or size, word -4, word vstProgram, length, chunk.
    void saveVstInstrChunk(MFile& f, unsigned instr, bool embedded);

    // 0x467D50: by magic RIFF / FORM / HILI / MSH\0 / SAFF / VSTi, else raw; volume and name from the file.
    void loadInstrumentFile(unsigned instrIdx, const std::string& path, bool keepParams);
    // 0x464930: RIFF WAVE (PCM, 1-2 ch, <= 16 bit; rate unless keepRate).
    void loadSampleWav(const std::string& path, unsigned instr, MFile& f, bool keepRate);
    // 0x464C70
    void loadSampleRaw(unsigned instr, MFile& f);
    // 0x464DB0: native sample header 'BBBBUUUUBBBBBBBB' + data.
    void loadSampleChunk(unsigned instr, MFile& f, bool noLoop);
    // 0x466A60: 8SVX / AIFF / MAUD; OM_Error_File on errors.
    void loadIffInstrument(unsigned instrIdx, MFile& f, bool keepParams, bool noLoop);
    // 0x4674B0: type HighLife, length-prefixed chunk to setChunk.
    void loadHighLifeInstrument(unsigned instrIdx, MFile& f);
    // 0x4675E0: types Midi / Vst, program + 'VSTi' chunk through the FXEngine.
    void loadVstiInstrument(unsigned instrIdx, MFile& f);
    // 0x467920: MSH header 'BBBBWWWWBBW', tables, waveforms; hybrid wave 0 is the sample.
    void loadSynthInstrument(unsigned instrIdx, MFile& f, bool keepParams, bool isHybrid);
};

// 0x46F7F0 (symbols: Song::findInstrForMidiChannel): on app().curSong (0
// without a song): the current instrument if its midiInChannel is ch, else
// the first instrument with ch; failing that the current one if its
// midiInChannel is 0, else the first with 0, else the current one.
unsigned findInstrumentForMidiChannel(uint8_t ch);

} // namespace med
