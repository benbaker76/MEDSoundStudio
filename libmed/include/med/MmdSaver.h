// Saving a Song as MMD3 (MED's MmdSave.cpp, 0x49DD30..0x4A1F00).
//
// MED had no saver object: saveMMD3 kept the MMD0 header and the MMD2song
// tail in stack buffers and the helper "methods" took them as `this`
// (writeSampleTable / writeBlocks: the MMD0 header; fillMMD2SongHeader /
// writePlaySeqsAndSections / writeTrackVolsPans: the 284-byte MMD2song
// tail). Here they are static members taking that header explicitly, with
// native values (MED stored them byte-swapped; Mmd2SongTail::write swaps).
// `fileOfs` is the running file offset every helper advances by what it
// wrote: the pointers stored in the headers are taken from it, not from
// MFile::tell, so it must stay exact.
//
// Every helper began with `if (!app_hasAltRegName()) return;` (the demo
// save gate): dropped, saving is always allowed (docs/PORTING.md).
#pragma once

#include "med/MmdFormat.h"

#include <array>
#include <cstdint>
#include <string>

namespace med {

class MFile;   // io.formats (med/MFile.h)
class Sample;
class Song;
class SubSong;

class MmdSaver {
public:
    // 0x4A08F0. Writes `song` to `path`: with allSubSongs every sub-song as
    // a module ('MMD3' then 'MCN3', chained by MMD0exp::nextmod), else the
    // current one. Instruments in use (ScanInstrsUsed over the saved
    // sub-songs, plus every named / MIDI / HighLife / VSTi instrument) up to
    // the highest one used are written; their data too when saveSamples
    // (type 0 writeSampleData, 2 Song::writeSynthInstr, 3
    // Song::saveHighLifeInstrument, 4 Song::saveVstInstrChunk), each
    // word-aligned. Finally the .vstfx sidecar (med/VstFxSidecar.h) is
    // written beside `path` when any mix group has VST plugins, else
    // removed.
    // deltaMode / packMode go to writeSampleData; mfileFlags was passed on
    // to MED's MFile constructor (MFile(path, write = 1, deltaMode,
    // mfileFlags)) and is kept for io.formats to interpret.
    // The status-bar message (string 301) is gone.
    static void saveMMD3(Song& song, const std::string& path, bool saveSamples, bool allSubSongs,
                         bool deltaMode, uint32_t packMode, int32_t mfileFlags);

    // 0x49DD30 (mmdWriteSampleData). Writes a plain sample: header (length
    // in bytes, type word kMmdSample16Bit / Stereo / Delta / Packed) and
    // data. packMode != 0 (kMmdPackAdpcm*): ADPCM per channel
    // (AdpcmCodec::encodeChannel), packed sizes patched afterwards; else
    // raw or, when deltaMode and the sample is not empty, delta-coded big
    // endian 16-bit or 8-bit (high byte) data. Also used by
    // Song::writeSynthInstr (io.formats) for a hybrid's sample.
    static void writeSampleData(MFile& f, const Sample& smp, bool deltaMode, uint32_t packMode);

    // 0x49E460 (writeMMD0SampleTable). Sets hdr.song = fileOfs, writes the
    // 63 MMD0sample entries (loop start / length in words for used sample
    // instruments, MIDI channel / preset for MIDI ones, svol =
    // (volume + 1) / 2, strans); unused instruments get {0, 0, 0, 0, 64, 0}.
    static void writeSampleTable(Mmd0Header& hdr, MFile& f, Song& song,
                                 const std::array<bool, kMmdNumSamples>& used, int32_t& fileOfs);

    // 0x49F170 (writePlaySeqs). For each PlaySeq: its PSeqCmd list (STOP,
    // POSJUMP entries) if any, the 42-byte header and the block numbers;
    // then the PlaySeq pointer table and the section table. Sets
    // playseqtable, sectiontable, numpseqs, songlen.
    static void writePlaySeqsAndSections(Mmd2SongTail& hdr, MFile& f, SubSong& ss, int32_t& fileOfs);

    // 0x49F600. numtracks = SubSong::maxNumTracks(); track volumes and pans
    // as byte arrays, each padded to an even length. Sets trackvols /
    // trackpans / numtracks.
    static void writeTrackVolsPans(Mmd2SongTail& hdr, MFile& f, SubSong& ss, int32_t& fileOfs);

    // 0x49F700. numblocks, flags3, voladj, channels, the first mix group's
    // echo settings, deftempo, playtransp, flags (VOLHEX always, STSLIDE),
    // flags2 (BPM + lines per beat - 1, MIX always), tempo2, mastervol.
    static void fillMMD2SongHeader(Mmd2SongTail& hdr, SubSong& ss);

    // 0x49F900. MMD1 blocks: names, extra command pages (command 0x0C
    // volumes converted back from 0..127 to hex 0..64), BlockInfo, block
    // headers and 4-byte cells; then the block pointer table (hdr.blockarr).
    static void writeBlocks(Mmd0Header& hdr, MFile& f, SubSong& ss, int32_t& fileOfs);

    // 0x49FFF0. The sub-song's MIDI dumps (data, MMDDump entries with
    // 20-byte names) then the MMDDumpData header and pointer table; returns
    // the MMDDumpData offset (MMD0exp::dumps).
    static int32_t writeMidiDumps(MFile& f, int32_t& fileOfs, SubSong& ss);
};

} // namespace med
