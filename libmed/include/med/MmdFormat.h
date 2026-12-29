// The MMD0..MMD3 module format (OctaMED / MED SoundStudio) as MED.exe reads
// (MmdLoader::loadMMD 0x46C6E0) and writes it (MmdSaver::saveMMD3 0x4A08F0).
//
// Everything on disk is big-endian and packed (no padding). MED read and
// wrote these structures with MFile::readStruct / writeStruct (0x462A50 /
// 0x462BC0), which walk a format string: B = uint8, C = int8, W = uint16,
// S = int16, U / L = uint32, packed, byte-swapped into native members in
// order. Each struct below keeps that format string (kFormat) and its size
// (kSize); its read() / write() do exactly what readStruct / writeStruct did
// with it, member by member through MFile, never by casting the struct.
// Offsets in the comments are file offsets relative to the struct's start
// (for the song structs: relative to the MMD0song / MMD2song start).
//
// Pointers in the format are file offsets (0 = absent).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace med {

class MFile;   // io.formats (med/MFile.h)

constexpr uint32_t mmdId(char a, char b, char c, char d) {
    return (uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) |
           (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d));
}

// Module ids. loadSongFile (0x46ED40) hands 'MMD0'..'MMD3' to the loader;
// the loader only looks at the low byte ('0'..'3'). The saver writes 'MMD3'
// for the first sub-song and 'MCN3' for every further one (multi-module:
// MMD0exp::nextmod chain, MMD0::extraSongs = sub-songs - 1).
constexpr uint32_t kMmd0 = mmdId('M', 'M', 'D', '0');
constexpr uint32_t kMmd1 = mmdId('M', 'M', 'D', '1');
constexpr uint32_t kMmd2 = mmdId('M', 'M', 'D', '2');
constexpr uint32_t kMmd3 = mmdId('M', 'M', 'D', '3');
constexpr uint32_t kMcn3 = mmdId('M', 'C', 'N', '3');

constexpr int kMmdNumSamples = 63;   // MMD0sample[63]

// ---------------------------------------------------------------------------
// MMD0 header, 52 bytes, "UUUWWUBBBBUUUUWWWWSBB".
struct Mmd0Header {
    static constexpr const char* kFormat = "UUUWWUBBBBUUUUWWWWSBB";
    static constexpr size_t kSize = 52;

    uint32_t id = 0;                    // +0  'MMD0'..'MMD3', 'MCN3'
    uint32_t modlen = 0;                // +4  whole file length (saver patches it at the end)
    uint32_t song = 0;                  // +8  -> MMD0song / MMD2song
    uint16_t psecnum = 0;               // +12 (player state, unused)
    uint16_t pseq = 0;                  // +14 (player state, unused)
    uint32_t blockarr = 0;              // +16 -> uint32 block pointers [numblocks]
    uint8_t mmdflags = 0;               // +20
    std::array<uint8_t, 3> reserved1{}; // +21
    uint32_t smplarr = 0;               // +24 -> uint32 instrument data pointers [numsamples]
    uint32_t reserved2 = 0;             // +28
    uint32_t expdata = 0;               // +32 -> MMD0exp
    uint32_t reserved3 = 0;             // +36
    uint16_t pstate = 0;                // +40 (player state, unused)
    uint16_t pblock = 0;                // +42
    uint16_t pline = 0;                 // +44
    uint16_t pseqnum = 0;               // +46
    int16_t actplayline = 0;            // +48 saver writes -1
    uint8_t counter = 0;                // +50
    uint8_t extraSongs = 0;             // +51 further modules following (first header only)

    void read(MFile& f);                // readStruct(kFormat) in 0x46C6E0
    void write(MFile& f) const;         // writeStruct(kFormat) in 0x4A08F0
};

// ---------------------------------------------------------------------------
// MMD0sample, 8 bytes, "WWBBBC"; MMD0song / MMD2song start with 63 of them.
struct Mmd0Sample {
    static constexpr const char* kFormat = "WWBBBC";
    static constexpr size_t kSize = 8;

    uint16_t rep = 0;                   // +0 loop start / 2 (words)
    uint16_t replen = 0;                // +2 loop length / 2 (words)
    uint8_t midich = 0;                 // +4 MIDI channel (0 = sample; 0xFF read as channel 0)
    uint8_t midipreset = 0;             // +5
    uint8_t svol = 0;                   // +6 volume 0..64 (Instrument::volume / 2, rounded up)
    int8_t strans = 0;                  // +7 transpose

    void read(MFile& f);
    void write(MFile& f) const;
};

// The song fields both MMD0song and MMD2song end with, 24 bytes at +764,
// "WCBBBBBBBBBBBBBBBBBBBBB".
struct MmdSongCommon {
    static constexpr const char* kFormat = "WCBBBBBBBBBBBBBBBBBBBBB";
    static constexpr size_t kSize = 24;
    static constexpr size_t kOffset = 764;   // in MMD0song / MMD2song

    uint16_t deftempo = 0;              // +764
    int8_t playtransp = 0;              // +766
    uint8_t flags = 0;                  // +767 MmdFlags
    uint8_t flags2 = 0;                 // +768 MmdFlags2 (+ lines per beat - 1 in the low 5 bits)
    uint8_t tempo2 = 0;                 // +769 ticks per line
    std::array<uint8_t, 16> trkvol{};   // +770 MMD0/1 track volumes (MMD2+: unused)
    uint8_t mastervol = 0;              // +786 song volume 0..64
    uint8_t numsamples = 0;             // +787

    void read(MFile& f);
    void write(MFile& f) const;
};

// MMD0song (MMD0 / MMD1) after the sample array: +504, "WW" + 256 bytes.
struct Mmd0SongTail {
    static constexpr size_t kOffset = 504;
    static constexpr size_t kSize = 284;     // to the end of the 788-byte MMD0song

    uint16_t numblocks = 0;             // +504
    uint16_t songlen = 0;               // +506
    std::array<uint8_t, 256> playseq{}; // +508 block numbers
    MmdSongCommon common;               // +764

    void read(MFile& f);                // "WW", read(256), MmdSongCommon in 0x46C6E0
};

// MMD2song (MMD2 / MMD3) after the sample array: +504, 284 bytes:
// "WWUUUWWUUWWBBWC" (37 bytes), 223 bytes skipped, MmdSongCommon.
// The saver (fillMMD2SongHeader, writePlaySeqsAndSections,
// writeTrackVolsPans) fills one of these in memory while it writes the
// tables it points to, then writes it after the sample array (MED kept it
// as a 284-byte buffer with the values already byte-swapped; here the
// values are native and write() swaps).
struct Mmd2SongTail {
    static constexpr const char* kFormat = "WWUUUWWUUWWBBWC";
    static constexpr size_t kOffset = 504;
    static constexpr size_t kSize = 284;
    static constexpr size_t kPadSize = 223;  // +541..+763

    uint16_t numblocks = 0;             // +504
    uint16_t songlen = 0;               // +506 sections
    uint32_t playseqtable = 0;          // +508 -> uint32 PlaySeq pointers [numpseqs]
    uint32_t sectiontable = 0;          // +512 -> uint16 playseq numbers [songlen]
    uint32_t trackvols = 0;             // +516 -> uint8 [numtracks]
    uint16_t numtracks = 0;             // +520
    uint16_t numpseqs = 0;              // +522
    uint32_t trackpans = 0;             // +524 -> int8 [numtracks]
    uint32_t flags3 = 0;                // +528 MmdFlags3
    uint16_t voladj = 0;                // +532 master volume percent (SubSong::masterVolume)
    uint16_t channels = 0;              // +534 (SubSong::numTracks)
    uint8_t mixEchoType = 0;            // +536 first mix group: 0 none, 1..4 (MixGroup echo type)
    uint8_t mixEchoDepth = 0;           // +537 (MixGroup+88) 1..6
    uint16_t mixEchoLen = 0;            // +538 (MixGroup+90)
    int8_t mixStereoSep = 0;            // +540 (MixGroup+92) -4..4
    //                                     +541 223 bytes zero
    MmdSongCommon common;               // +764

    void read(MFile& f);                // readStruct, skip(223), MmdSongCommon in 0x46C6E0
    void write(MFile& f) const;         // MED: MFile::write(buffer, 284) in 0x4A08F0
};

// MmdSongCommon::flags.
enum MmdFlags : uint8_t {
    kMmdFlagFilterOn = 0x01,
    kMmdFlagJumpingOn = 0x02,
    kMmdFlagJump8th = 0x04,
    kMmdFlagInstrsAtt = 0x08,
    kMmdFlagVolHex = 0x10,     // command 0x0C volumes are hex (else BCD): ScanConvertOldVolToNew(hex); always set on save
    kMmdFlagSTSlide = 0x20,    // SubSong::flags |= 0x02
    kMmdFlag8Channel = 0x40,   // old 8-channel mode: ScanSongConvertTempo, extra tracks for channelsplit
    kMmdFlagSlowHQ = 0x80,
};
// MmdSongCommon::flags2.
enum MmdFlags2 : uint8_t {
    kMmdFlag2BMask = 0x1F,     // lines per beat - 1
    kMmdFlag2Bpm = 0x20,       // TempoSettings::bpmMode
    kMmdFlag2Mix = 0x80,       // mix mode; when clear the loader runs ScanSongConvertToMixMode
};
// Mmd2SongTail::flags3.
enum MmdFlags3 : uint32_t {
    kMmdFlag3Stereo = 0x1,     // SubSong::flags 0x04
    kMmdFlag3FreePan = 0x2,    // SubSong::setFlag8
    kMmdFlag3GM = 0x4,         // SubSong::setFlag10
};

// ---------------------------------------------------------------------------
// MMD2 playing sequence: 42-byte header then uint16 seq[length]. Entries
// >= 0x8000 are skipped on load.
struct MmdPlaySeqHeader {
    static constexpr size_t kSize = 42;

    std::array<char, 32> name{};        // +0
    uint32_t commandOffs = 0;           // +32 -> PSeqCmd list (0 none)
    uint32_t reserved = 0;              // +36
    uint16_t length = 0;                // +40
    //                                     +42 uint16 seq[length]

    void read(MFile& f);
    void write(MFile& f) const;
};

// PSeqCmd: {uint16 offset; uint8 cmdNumber; uint8 extraCount; uint8 extra[]},
// ended by {0xFFFF, 0, 0}.
constexpr uint16_t kPSeqCmdEndOffset = 0xFFFF;
enum MmdPSeqCmd : uint8_t {
    kPSeqCmdStop = 1,          // PlaySeqEntry::type 1
    kPSeqCmdPosJump = 2,       // extra: uint16 position; PlaySeqEntry::type 2
};

// ---------------------------------------------------------------------------
// Blocks. MMD0: {uint8 numtracks; uint8 lines - 1}, 3-byte cells.
// MMD1+: {uint16 numtracks; uint16 lines - 1; uint32 blockinfo}, 4-byte
// cells {note, instrument, command, argument}.
constexpr size_t kMmd0BlockHeaderSize = 2;
constexpr size_t kMmd1BlockHeaderSize = 8;

// BlockInfo, 36 bytes, "UUUUUUUUU".
struct MmdBlockInfo {
    static constexpr const char* kFormat = "UUUUUUUUU";
    static constexpr size_t kSize = 36;

    uint32_t hlmask = 0;                // +0
    uint32_t blockname = 0;             // +4  -> char[blocknamelen]
    uint32_t blocknamelen = 0;          // +8
    uint32_t pagetable = 0;             // +12 -> {uint16 numPages; uint16 reserved; uint32 page[numPages]}
                                        //        each page: {cmd, arg} per cell
    uint32_t cmdexttable = 0;           // +16 -> uint32 [numCmdPages]: per cell a second argument byte
    std::array<uint32_t, 4> reserved{}; // +20

    void read(MFile& f);
    void write(MFile& f) const;
};

// ---------------------------------------------------------------------------
// MMD0exp, "UUWWUUUWWUUBBBBUUUUUUUUU", followed by a tag list
// (MmdChunkTable) ended by a zero tag. MED's format string covers only 76
// bytes (+0..+75): the loader reads the tag list from +76, and the saver
// writes 76 bytes and the tag list right after them, but advances its
// running file offset by 80 (kSaverAdvance). The tag list therefore sits at
// +76 and the next module (or the file's end) 4 bytes after where it ends.
struct Mmd0Exp {
    static constexpr const char* kFormat = "UUWWUUUWWUUBBBBUUUUUUUUU";
    static constexpr size_t kSize = 76;           // what read() / write() transfer
    static constexpr size_t kSaverAdvance = 80;   // what saveMMD3 adds to its file offset

    uint32_t nextmod = 0;               // +0  -> next module header ('MCN3')
    uint32_t expSmp = 0;                // +4  -> InstrExt [sExtEntries]
    uint16_t sExtEntries = 0;           // +8
    uint16_t sExtEntrsz = 0;            // +10 MED writes 24
    uint32_t annotxt = 0;               // +12 -> zero-terminated text -> Song::name (+10368, Song::getName)
    uint32_t annolen = 0;               // +16
    uint32_t iinfo = 0;                 // +20 -> InstrInfo [iExtEntries]
    uint16_t iExtEntries = 0;           // +24
    uint16_t iExtEntrsz = 0;            // +26 MED writes 42
    uint32_t jumpmask = 0;              // +28
    uint32_t rgbtable = 0;              // +32
    std::array<uint8_t, 4> channelsplit{};  // +36
    uint32_t nInfo = 0;                 // +40
    uint32_t songname = 0;              // +44 -> SubSong::name
    uint32_t songnamelen = 0;           // +48
    uint32_t dumps = 0;                 // +52 -> MMDDumpData
    uint32_t mmdinfo = 0;               // +56 -> MMDInfo (type 1 text) -> Song::annotation (+10372)
    uint32_t mmdrexx = 0;               // +60
    uint32_t mmdcmd3x = 0;              // +64 -> MMDMIDICmd3x
    uint32_t trackinfoOfs = 0;          // +68 -> uint32 [numtracks] -> track tag lists
    uint32_t effectinfoOfs = 0;         // +72 -> uint32 [mix groups] -> effect tag lists
    uint32_t reserved = 0;              // +76 never read or written by MED
    //                                     +76 tag list (kMmdExpTag*)

    void read(MFile& f);
    void write(MFile& f) const;
};

// InstrExt, MED writes 24 bytes per instrument (s_ext_entrsz 24) and reads
// whatever prefix the file's entry size covers (>= 2, 4, 8, 18, 19, 20, 24).
// The port writes 28: MED kept the default rate only as the nearest note
// (44100 Hz came back as 44701), so the exact rate follows. MED and other
// readers step by the entry size and skip it.
struct MmdInstrExt {
    static constexpr size_t kSize = 28;

    uint8_t hold = 0;                   // +0  Instrument::hold (<= 128)
    uint8_t decay = 0;                  // +1  Instrument::decay (<= 128)
    uint8_t suppressMidiOff = 0;        // +2  Instrument::flags 0x10
    int8_t finetune = 0;                // +3
    uint8_t defaultPitch = 0;           // +4  "BBW" at +4
    uint8_t instrFlags = 0;             // +5  MmdInstrFlags
    uint16_t longMidiPreset = 0;        // +6  Instrument::midiProgram
    uint8_t outputDevice = 0;           // +8  "BB" at +8
    uint8_t reserved = 0;               // +9
    uint32_t longRepeat = 0;            // +10 "UU" at +10: loop start (frames)
    uint32_t longReplen = 0;            // +14 loop length
    uint8_t volume = 0;                 // +18 0..127
    uint8_t outputPort = 0;             // +19 MIDI port; 0xFE = config 2700, >= 0x80 = config 2701
    int32_t midiBank = 0;               // +20 MED reads and writes this as a NATIVE
                                        //     (little-endian) int32 (MFile::readLE32s /
                                        //     writeLE32s), not OctaMED's big-endian UWORD.
    uint32_t defaultFreq = 0;           // +24 (port) Hz, big-endian; 0 = none. Used only
                                        //     when it agrees with defaultPitch.
};
enum MmdInstrFlags : uint8_t {
    kMmdInstrLoop = 0x01,      // SampleData::loop
    kMmdInstrExtPreset = 0x02, // Instrument::flags 0x02
    kMmdInstrDisabled = 0x04,  // Instrument::flags 0x04
    kMmdInstrPingPong = 0x08,  // SampleData::pingPong
};

// InstrInfo: the instrument name. MED writes 42-byte entries (i_ext_entrsz
// 42) and reads 40 bytes when the entry size is >= 40.
constexpr size_t kMmdInstrInfoSize = 42;
constexpr size_t kMmdInstrNameLen = 40;

// MMDInfo, 12 bytes, "UWWU", then `length` bytes of data.
struct MmdInfo {
    static constexpr const char* kFormat = "UWWU";
    static constexpr size_t kSize = 12;
    static constexpr uint16_t kTypeText = 1;   // annotation (LF on disk, CRLF in memory)

    uint32_t next = 0;                  // +0
    uint16_t reserved = 0;              // +4
    uint16_t type = 0;                  // +6
    uint32_t length = 0;                // +8

    void read(MFile& f);
    void write(MFile& f) const;
};

// MMDDumpData: {uint16 numdumps; uint16 reserved; uint32 reserved} then
// uint32 MMDDump pointers [numdumps] (the loader keeps at most 256).
// MMDDump: {uint32 length; uint32 data; uint16 extLen; char name[20]}.
constexpr size_t kMmdDumpDataHeaderSize = 8;
constexpr size_t kMmdDumpHeaderSize = 10;
constexpr size_t kMmdDumpNameLen = 20;
constexpr unsigned kMmdMaxDumps = 256;

// MMDMIDICmd3x, 12 bytes, "BBWUU": the user MIDI controller commands
// 0x31..0x3F (SubSong::midiCmd3x, at most 15).
struct MmdMidiCmd3x {
    static constexpr const char* kFormat = "BBWUU";
    static constexpr size_t kSize = 12;

    uint8_t structVers = 0;             // +0
    uint8_t pad = 0;                    // +1
    uint16_t numOfSettings = 0;         // +2
    uint32_t ctrlrTypes = 0;            // +4 -> uint8 [n]   (MidiCmdDef::type, < 9)
    uint32_t ctrlrNumbers = 0;          // +8 -> uint16 [n]  (MidiCmdDef::number, < 0x4000)

    void read(MFile& f);
    void write(MFile& f) const;
};

// ---------------------------------------------------------------------------
// Tag lists ({uint32 tag; uint32 value} pairs, ended by tag 0), read with
// MmdChunkTable. A tag with kMmdTagMustKnow that nobody read makes the load
// fail (string 242); kMmdTagMustWarn adds a warning (string 243).
constexpr uint32_t kMmdTagEnd = 0;
constexpr uint32_t kMmdTagPtr = 0x80000000;      // value is a file offset
constexpr uint32_t kMmdTagMustKnow = 0x40000000;
constexpr uint32_t kMmdTagMustWarn = 0x20000000;

// After MMD0exp.
constexpr uint32_t kMmdExpTagNumFxGroups = 1;    // mix groups (the first exists already)
// Track info (MMD0exp::trackinfoOfs).
constexpr uint32_t kMmdTrkTagName = kMmdTagPtr | 1;    // track name (<= 81 bytes)
constexpr uint32_t kMmdTrkTagNameLen = 2;
constexpr uint32_t kMmdTrkTagFxGroup = 3;              // MixGroupList::setTrackGroup
// Effect (mix group) info (MMD0exp::effectinfoOfs).
constexpr uint32_t kMmdFxTagType = 1;                  // echo type 0..4 (default 0)
constexpr uint32_t kMmdFxTagEchoLen = 2;               // default 300
constexpr uint32_t kMmdFxTagEchoDepth = 3;             // default 2
constexpr uint32_t kMmdFxTagStereoSep = 4;             // default 0
constexpr uint32_t kMmdFxTagGroupName = kMmdTagPtr | 5;  // group name (<= 80 bytes)
constexpr uint32_t kMmdFxTagGroupNameLen = 6;

// ---------------------------------------------------------------------------
// Instrument data (MMD0::smplarr entries). A plain sample starts with
// MmdSampleHeader (med/MmdSampleHeader.h); its type word < 0 marks the
// other kinds:
enum MmdInstrDataType : int16_t {
    kMmdTypeSynth = -1,        // SynthInstr, Song::loadSynthInstrument / writeSynthInstr
    kMmdTypeHybrid = -2,       // SynthInstr + embedded sample
    kMmdTypeHighLife = -3,     // Song::loadHighLifeInstrument / saveHighLifeInstrument
    kMmdTypeVsti = -4,         // Song::loadVstiInstrument / saveVstInstrChunk
};
// Sample type word flags (low 4 bits: Amiga octave types, 1..6 and > 7
// unsupported: strings 247 / 248).
enum MmdSampleFlags : uint16_t {
    kMmdSample16Bit = 0x10,    // length on disk is in bytes: halved
    kMmdSampleStereo = 0x20,   // planar: left then right
    kMmdSampleDelta = 0x40,    // delta coded
    kMmdSamplePacked = 0x80,   // {uint16 packType; uint16 subType; uint16 pad; uint32 packedSize[channels]}
};
// Pack modes: (packType << 16) | subType. packType 1 = ADPCM
// (AdpcmCodec, io.formats) with subType 1 G.723-40, 2 G.721, 3 G.723-24
// (codec mode = subType - 1).
constexpr uint32_t kMmdPackNone = 0;
constexpr uint32_t kMmdPackAdpcm40 = 0x10001;
constexpr uint32_t kMmdPackAdpcm32 = 0x10002;
constexpr uint32_t kMmdPackAdpcm24 = 0x10003;

// The MMD SynthInstr header as Song::writeSynthInstr (0x465D10) and
// Song::loadSynthInstrument (0x467920, io.formats) use it. Layout only: the
// code that reads and writes it is io.formats'.
struct MmdSynthInstrHeader {
    static constexpr size_t kSize = 278;
    static constexpr uint32_t kFileTag = mmdId('M', 'S', 'H', '\0');  // instrument file
    static constexpr uint32_t kMmdLength = 272;                      // inside an MMD

    uint32_t length = 0;                // +0  272 in an MMD, 'MSH\0' in a file
    int16_t type = 0;                   // +4  -1 synth, -2 hybrid
    uint8_t defaultPitch = 0;           // +6
    std::array<uint8_t, 3> reserved{};  // +7
    uint16_t rep = 0;                   // +10 words
    uint16_t replen = 0;                // +12 words
    uint16_t voltbllen = 0;             // +14
    uint16_t wftbllen = 0;              // +16
    uint8_t volspeed = 0;               // +18
    uint8_t wfspeed = 0;                // +19
    uint16_t wforms = 0;                // +20
    std::array<uint8_t, 128> voltbl{};  // +22
    std::array<uint8_t, 128> wftbl{};   // +150
    //                                     +278 uint32 waveform offsets [wforms]
};

} // namespace med
