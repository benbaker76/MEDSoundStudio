// MmdSaver: writing a Song as MMD3 (MED's MmdSave.cpp, 0x49DD30..0x4A08F0).
#include "med/MmdSaver.h"

#include "Formats/MmdUtil.h"
#include "med/AdpcmCodec.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MidiSysexMsg.h"
#include "med/MixGroup.h"
#include "med/ScanInstrsUsed.h"
#include "med/ScanUsesExtCmds.h"
#include "med/Song.h"
#include "med/VstFxSidecar.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <vector>

namespace med {

namespace {

// A string written with its terminating NUL (MED: MFile::write(s, strlen + 1)).
uint32_t writeCStringZ(MFile& f, const std::string& s)
{
    const char* p = s.c_str();
    const uint32_t len = uint32_t(std::strlen(p)) + 1;
    f.write(p, int32_t(len));
    return len;
}

// strcpy of a name into a zeroed fixed buffer that is then written whole:
// the bytes that land inside the buffer.
void copyName(char* buf, size_t bufSize, const std::string& name)
{
    const char* p = name.c_str();
    std::memcpy(buf, p, std::min(std::strlen(p) + 1, bufSize));
}

} // namespace

// 0x49DD30 (symbols: mmdWriteSampleData)
void MmdSaver::writeSampleData(MFile& f, const Sample& smp, bool deltaMode, uint32_t packMode)
{
    static const SampleData kEmpty;
    const SampleData& d = smp.data ? *smp.data : kEmpty;
    const bool stereo = d.numChannels == 2;

    // Length in bytes for 16-bit samples, frames for 8-bit (per channel).
    f.writeBE32(uint32_t(d.length * ((smp.is16Bit ? 1 : 0) + 1)));
    uint16_t type = smp.is16Bit ? kMmdSample16Bit : 0;
    if (stereo)
        type |= kMmdSampleStereo;
    if (d.length < 1)
        deltaMode = false;
    if (packMode)
        type |= kMmdSamplePacked;
    else if (deltaMode)
        type |= kMmdSampleDelta;
    f.writeBE16(type);

    int32_t sizePos = 0;
    if (packMode) {
        f.writeBE32(packMode);   // uint16 packType, uint16 subType
        f.writeBE16(0);
        sizePos = f.tell();
        f.writeBE32(0);          // packed sizes, patched below
        if (stereo)
            f.writeBE32(0);
    }

    const uint16_t channels = d.length ? uint16_t((stereo ? 1 : 0) + 1) : 0;
    if (packMode >> 16) {
        if (packMode >> 16 == 1) {
            // MED left these uninitialised (written as they were for an empty sample).
            int32_t packed[2] = {0, 0};
            for (uint16_t ch = 0; ch < channels; ++ch)
                AdpcmCodec::encodeChannel(f, smp, ch, int(uint16_t(packMode)) - 1, packed[ch]);
            f.seek(sizePos);
            f.writeBE32(uint32_t(packed[0]));
            if (stereo)
                f.writeBE32(uint32_t(packed[1]));
            f.seekEnd();
        }
        return;
    }

    for (uint16_t ch = 0; ch < channels; ++ch) {
        const int16_t* src = d.channel(ch);
        const uint32_t len = uint32_t(d.length);
        if (smp.is16Bit) {
            if (deltaMode) {
                int16_t prev = src[0];
                f.writeBE16s(prev);
                for (uint32_t i = 1; i < len; ++i) {
                    const int16_t cur = src[i];
                    f.writeBE16s(int16_t(cur - prev));
                    prev = cur;
                }
            } else {
                for (uint32_t i = 0; i < len; ++i)
                    f.writeBE16s(src[i]);
            }
        } else if (deltaMode) {
            // MED bug kept: the first value of an 8-bit delta channel is
            // written as a 16-bit word (the loader reads one byte), so the
            // data runs one byte longer per channel than the header says.
            int8_t prev = int8_t(src[0] / 256);
            f.writeBE16s(prev);
            for (uint32_t i = 1; i < len; ++i) {
                const int32_t cur = src[i] / 256;   // truncating, as MED's cdq/and/add/sar
                f.writeS8(int8_t(uint8_t(cur) - uint8_t(prev)));
                prev = int8_t(cur);
            }
        } else {
            for (uint32_t i = 0; i < len; ++i)
                f.writeS8(int8_t(uint16_t(src[i]) >> 8));   // high byte
        }
    }
}

// 0x49E460 (symbols: writeMMD0SampleTable)
void MmdSaver::writeSampleTable(Mmd0Header& hdr, MFile& f, Song& song,
                                const std::array<bool, kMmdNumSamples>& used, int32_t& fileOfs)
{
    hdr.song = uint32_t(fileOfs);
    for (int i = 0; i < kMmdNumSamples; ++i) {
        Mmd0Sample e;
        e.svol = 64;   // unused entries
        if (used[size_t(i)]) {
            Instrument& ins = song.instruments[size_t(i)];
            if (ins.type == InstrumentType::Midi) {
                e.midich = uint8_t(ins.midiChannel);
                e.midipreset = uint8_t(ins.midiProgram);
                if (!e.midich)
                    e.midich = 0xFF;
            } else if (Sample* smp = ins.sample(); smp && smp->data) {
                e.rep = uint16_t(smp->data->loopStart / 2);
                e.replen = uint16_t((smp->data->loopEnd - smp->data->loopStart) / 2);
            }
            e.svol = ins.volume ? uint8_t((uint8_t(ins.volume) + 1) / 2) : 0;
            e.strans = int8_t(ins.transpose);
        }
        e.write(f);
        fileOfs += 8;
    }
}

// 0x49F170 (symbols: writePlaySeqs)
void MmdSaver::writePlaySeqsAndSections(Mmd2SongTail& hdr, MFile& f, SubSong& ss, int32_t& fileOfs)
{
    std::vector<uint32_t> table(ss.playSeqs.size());
    for (size_t idx = 0; idx < ss.playSeqs.size(); ++idx) {
        PlaySeq& ps = *ss.playSeqs[idx];

        // The PSeqCmd list goes first; cmdOfs is where it starts.
        uint32_t cmdOfs = 0;
        for (size_t i = 0; i < ps.entries.size(); ++i) {
            const PlaySeqEntry& e = *ps.entries[i];
            if (e.type <= 0)
                continue;
            if (!cmdOfs)
                cmdOfs = uint32_t(fileOfs);
            f.writeBE16(uint16_t(i));
            if (e.type == 1) {
                f.writeU8(kPSeqCmdStop);
                f.writeU8(0);
                fileOfs += 4;
            } else if (e.type == 2) {
                f.writeU8(kPSeqCmdPosJump);
                f.writeU8(2);
                f.writeBE16(uint16_t(e.value));
                fileOfs += 6;
            }
            // MED bug kept: any other command type writes its 2-byte offset
            // and nothing else, and fileOfs does not count those 2 bytes.
        }
        if (cmdOfs) {
            f.writeBE16(kPSeqCmdEndOffset);
            f.writeBE16(0);
            fileOfs += 4;
        }

        // 40 bytes {name[32], commandOffs, reserved}: MED filled the command
        // offset first, then strcpy'd the name over the buffer.
        char buf[40] = {};
        buf[32] = char(cmdOfs >> 24);
        buf[33] = char(cmdOfs >> 16);
        buf[34] = char(cmdOfs >> 8);
        buf[35] = char(cmdOfs);
        copyName(buf, sizeof buf, ps.name);
        f.write(buf, 40);
        f.writeBE16(uint16_t(ps.entries.size()));
        table[idx] = uint32_t(fileOfs);
        fileOfs += 42;
        for (const auto& e : ps.entries)
            f.writeBE16(uint16_t(e->value));
        fileOfs += int32_t(2 * ps.entries.size());
        ++hdr.numpseqs;
    }

    hdr.playseqtable = uint32_t(fileOfs);
    for (uint32_t ofs : table) {
        f.writeBE32(ofs);
        fileOfs += 4;
    }

    hdr.sectiontable = uint32_t(fileOfs);
    hdr.songlen = uint16_t(ss.sections.size());
    for (unsigned i = 0; i < hdr.songlen; ++i) {
        f.writeBE16(uint16_t(ss.sections[i]));
        fileOfs += 2;
    }
}

// 0x49F600
void MmdSaver::writeTrackVolsPans(Mmd2SongTail& hdr, MFile& f, SubSong& ss, int32_t& fileOfs)
{
    // MED read past its 64-entry arrays for blocks wider than 64 tracks
    // (only possible from an MMD0); those bytes are written as 0 here.
    const int n = ss.maxNumTracks();
    hdr.numtracks = uint16_t(n);
    hdr.trackvols = uint32_t(fileOfs);
    for (int i = 0; i < n; ++i)
        f.writeU8(i < MaxTracks ? ss.trackVolume[size_t(i)] : 0);
    fileOfs += n;
    mmd::padToEven(f, fileOfs);

    hdr.trackpans = uint32_t(fileOfs);
    for (int i = 0; i < n; ++i)
        f.writeS8(i < MaxTracks ? ss.trackPan[size_t(i)] : int8_t(0));
    fileOfs += n;
    mmd::padToEven(f, fileOfs);
}

// 0x49F700
void MmdSaver::fillMMD2SongHeader(Mmd2SongTail& hdr, SubSong& ss)
{
    hdr.numblocks = uint16_t(ss.blocks.size());
    if (ss.flags & 4)
        hdr.flags3 |= kMmdFlag3Stereo;
    if (ss.flags & 8)
        hdr.flags3 |= kMmdFlag3FreePan;
    if (ss.flags & 0x10)
        hdr.flags3 |= kMmdFlag3GM;
    hdr.voladj = uint16_t(ss.masterVolume);
    hdr.channels = uint16_t(ss.numTracks);

    // The first mix group's echo settings (MED read through a null group
    // pointer if there was none).
    if (const MixGroup* g0 = ss.mixGroups ? ss.mixGroups->group(0) : nullptr) {
        if (g0->effectType >= 1 && g0->effectType <= 4)
            hdr.mixEchoType = uint8_t(g0->effectType);
        hdr.mixEchoDepth = g0->echoLevel;
        hdr.mixEchoLen = g0->delayMs;
        hdr.mixStereoSep = g0->stereoSep;
    }

    hdr.common.deftempo = ss.tempo.tempo;
    hdr.common.playtransp = int8_t(ss.playTranspose);
    hdr.common.flags |= kMmdFlagVolHex;
    if (ss.flags & 2)
        hdr.common.flags |= kMmdFlagSTSlide;
    if (ss.tempo.bpmMode) {
        hdr.common.flags2 |= kMmdFlag2Bpm;
        hdr.common.flags2 |= uint8_t((ss.tempo.linesPerBeat - 1) & kMmdFlag2BMask);
    }
    hdr.common.flags2 |= kMmdFlag2Mix;
    hdr.common.tempo2 = uint8_t(ss.tempo.ticksPerLine);
    hdr.common.mastervol = uint8_t(ss.songVolume);
}

// 0x49F900
void MmdSaver::writeBlocks(Mmd0Header& hdr, MFile& f, SubSong& ss, int32_t& fileOfs)
{
    std::vector<uint32_t> blockPtrs(ss.blocks.size());
    for (size_t i = 0; i < ss.blocks.size(); ++i) {
        Block& b = *ss.blocks[i];
        const int tracks = b.numTracks;
        const int lines = b.numLines;
        MmdBlockInfo bi;
        bool hasInfo = false;

        if (!b.name.empty() && b.name[0]) {
            bi.blockname = uint32_t(fileOfs);
            const uint32_t len = writeCStringZ(f, b.name);
            fileOfs += int32_t(len);
            bi.blocknamelen = len;
            mmd::padToEven(f, fileOfs);
            hasInfo = true;
        }

        // Command pages 1..n-1: {cmd, arg} per cell. Volume command 0x0C
        // goes back to the old 0..64 range (0x80 stays 128).
        if (b.numCmdPages > 1) {
            std::vector<uint32_t> pages(size_t(b.numCmdPages - 1));
            for (int p = 1; p < b.numCmdPages; ++p) {
                pages[size_t(p - 1)] = uint32_t(fileOfs);
                for (int line = 0; line < lines; ++line) {
                    for (int trk = 0; trk < tracks; ++trk) {
                        const CmdCell& c = b.cmd(p, line, trk);
                        f.writeU8(c.cmd);
                        if (!c.cmd || c.cmd == 0x19) {
                            f.writeU8(c.arg2);
                        } else if (c.cmd == 0x0C) {
                            const uint8_t v = c.arg1;
                            if (!v)
                                f.writeU8(0);
                            else if (v < 0x80)
                                f.writeU8(uint8_t((v + 1) / 2));
                            else if (v == 0x80)
                                f.writeU8(128);
                            else
                                f.writeU8(uint8_t((v - 127) / 2));
                        } else {
                            f.writeU8(c.arg1);
                        }
                        fileOfs += 2;
                    }
                }
            }
            bi.pagetable = uint32_t(fileOfs);
            f.writeBE16(uint16_t(b.numCmdPages - 1));
            f.writeBE16(0);
            fileOfs += 4;
            for (uint32_t ofs : pages) {
                f.writeBE32(ofs);
                fileOfs += 4;
            }
            hasInfo = true;
        }

        // The second argument bytes, only when some cell needs them.
        ScanUsesExtCmds scan;
        for (int trk = 0; trk < tracks; ++trk)
            scan.scanRange(b, trk, 0, trk, lines - 1);
        uint32_t infoOfs = 0;
        if (scan.found) {
            std::vector<uint32_t> ext(size_t(b.numCmdPages));
            for (int p = 0; p < b.numCmdPages; ++p) {
                ext[size_t(p)] = uint32_t(fileOfs);
                for (int line = 0; line < lines; ++line) {
                    for (int trk = 0; trk < tracks; ++trk) {
                        const CmdCell& c = b.cmd(p, line, trk);
                        if (!c.cmd || c.cmd == 0x19 || c.cmd == 0x0C)
                            f.writeU8(c.arg1);
                        else
                            f.writeU8(c.arg2);
                        ++fileOfs;
                    }
                }
                mmd::padToEven(f, fileOfs);
            }
            bi.cmdexttable = uint32_t(fileOfs);
            for (uint32_t ofs : ext) {
                f.writeBE32(ofs);
                fileOfs += 4;
            }
        }
        if (scan.found || hasInfo) {
            infoOfs = uint32_t(fileOfs);
            bi.write(f);
            fileOfs += int32_t(MmdBlockInfo::kSize);
        }

        // MMD1 block: header and 4-byte cells (page 0).
        blockPtrs[i] = uint32_t(fileOfs);
        f.writeBE16(uint16_t(tracks));
        f.writeBE16(uint16_t(lines - 1));
        f.writeBE32(infoOfs);
        fileOfs += 8;
        for (int line = 0; line < lines; ++line) {
            for (int trk = 0; trk < tracks; ++trk) {
                const NoteCell& n = b.note(line, trk);
                const CmdCell& c = b.cmd(0, line, trk);
                f.writeU8(n.note);
                f.writeU8(n.instr);
                f.writeU8(c.cmd);
                f.writeU8((!c.cmd || c.cmd == 0x19) ? c.arg2 : c.arg1);
                fileOfs += 4;
            }
        }
    }

    hdr.blockarr = uint32_t(fileOfs);
    for (uint32_t ofs : blockPtrs) {
        f.writeBE32(ofs);
        fileOfs += 4;
    }
}

// 0x49FFF0
int32_t MmdSaver::writeMidiDumps(MFile& f, int32_t& fileOfs, SubSong& ss)
{
    const size_t n = ss.midiDumps.size();
    std::vector<uint32_t> table(n);
    for (size_t i = 0; i < n; ++i) {
        const MidiDump& d = *ss.midiDumps[i];
        const uint32_t len = uint32_t(d.data.size());
        const int32_t dataOfs = fileOfs;
        for (uint32_t k = 0; k < len; ++k)
            f.writeU8(midiSysexByteAt(d, k));
        fileOfs += int32_t(len);
        mmd::padToEven(f, fileOfs);

        // MMDDump {length, data, ext_len 20, name[20]}.
        table[i] = uint32_t(fileOfs);
        f.writeBE32(len);
        f.writeBE32(uint32_t(dataOfs));
        char name[21] = {};
        copyName(name, sizeof name, d.name);
        f.writeBE16(uint16_t(kMmdDumpNameLen));
        f.write(name, int32_t(kMmdDumpNameLen));
        fileOfs += 30;
    }

    // MMDDumpData {numdumps, reserved[3 words]} and the pointer table.
    const int32_t dumpData = fileOfs;
    f.writeBE16(uint16_t(n));
    f.writeBE16(0);
    f.writeBE32(0);
    fileOfs += 8;
    for (uint32_t ofs : table) {
        f.writeBE32(ofs);
        fileOfs += 4;
    }
    return dumpData;
}

// 0x4A08F0
void MmdSaver::saveMMD3(Song& song, const std::string& path, bool saveSamples, bool allSubSongs,
                        bool deltaMode, uint32_t packMode, int32_t mfileFlags)
{
    MFile f(path, true, deltaMode, mfileFlags != 0);
    ScopedStatus status(loadStr(301));

    int32_t fileOfs = 0;
    int32_t smplarr = 0;   // the first module's instrument pointer table
    const uint32_t numModules = allSubSongs ? uint32_t(song.subSongs.size()) : 1u;

    // Instruments to save: those the saved sub-songs use; with all
    // sub-songs also every named, MIDI, HighLife and VSTi one.
    ScanInstrsUsed scan;
    if (allSubSongs) {
        for (uint32_t i = 0; i < numModules; ++i)
            scan.scan(*song.subSongs[i]);
        for (int i = 0; i < kMmdNumSamples; ++i) {
            const Instrument& ins = song.instruments[size_t(i)];
            if ((!ins.name.empty() && ins.name[0]) || ins.type == InstrumentType::Midi ||
                ins.type == InstrumentType::HighLife || ins.type == InstrumentType::Vst)
                scan.used[size_t(i)] = true;
        }
    } else {
        scan.scan(*song.curSubSong);
    }
    std::array<bool, kMmdNumSamples> used{};
    std::copy_n(scan.used.begin(), kMmdNumSamples, used.begin());
    // Instruments up to the highest one used are written.
    uint32_t numInstr = 0;
    for (uint32_t j = 1; j < 64; ++j) {
        if (scan.used[j - 1])
            numInstr = j;
    }
    std::vector<uint32_t> instrPtrs(numInstr);

    for (uint32_t m = 0; m < numModules;) {
        SubSong& ss = allSubSongs ? *song.subSongs[m] : *song.curSubSong;

        // MMD0 header: written now as a placeholder (MED wrote its
        // half-filled stack copy raw), rewritten at the end of the module.
        Mmd0Header hdr;
        if (m == 0) {
            hdr.id = kMmd3;
            if (allSubSongs)
                hdr.extraSongs = uint8_t(song.subSongs.size() - 1);
        } else {
            hdr.id = kMcn3;
        }
        hdr.actplayline = -1;
        const int32_t hdrOfs = fileOfs;
        {
            const uint8_t zeros[Mmd0Header::kSize] = {};
            f.write(zeros, int32_t(Mmd0Header::kSize));
        }
        fileOfs += int32_t(Mmd0Header::kSize);

        // Play sequences, track volumes / pans, then MMD0sample[63] and the
        // MMD2song tail (hdr.song points at the sample array).
        Mmd2SongTail tail;
        tail.common.numsamples = uint8_t(numInstr);
        fillMMD2SongHeader(tail, ss);
        writePlaySeqsAndSections(tail, f, ss, fileOfs);
        writeTrackVolsPans(tail, f, ss, fileOfs);
        writeSampleTable(hdr, f, song, used, fileOfs);
        tail.write(f);
        fileOfs += int32_t(Mmd2SongTail::kSize);

        // The instrument pointer table, filled in at the very end.
        if (m == 0 && saveSamples && numInstr) {
            smplarr = fileOfs;
            fileOfs += int32_t(4 * numInstr);
            for (uint32_t k = numInstr; k; --k)
                f.writeBE32(0);
        }
        hdr.smplarr = uint32_t(smplarr);

        writeBlocks(hdr, f, ss, fileOfs);

        Mmd0Exp exp;
        if (m == 0) {
            // Song-wide data, first module only.
            const std::string& songName = song.getName();
            if (!songName.empty() && songName[0]) {
                exp.annotxt = uint32_t(fileOfs);
                const uint32_t len = writeCStringZ(f, songName);
                fileOfs += int32_t(len);
                exp.annolen = len;
            }
            mmd::padToEven(f, fileOfs);

            // InstrExt, 28 bytes each (MED: 24).
            exp.sExtEntries = uint16_t(numInstr);
            exp.expSmp = numInstr ? uint32_t(fileOfs) : 0;
            exp.sExtEntrsz = uint16_t(MmdInstrExt::kSize);
            if (numInstr) {
                fileOfs += int32_t(MmdInstrExt::kSize * numInstr);
                for (uint32_t i = 0; i < numInstr; ++i) {
                    Instrument& ins = song.instruments[i];
                    const Sample* smp = ins.sample();
                    const SampleData* d = smp ? smp->data.get() : nullptr;
                    f.writeU8(uint8_t(ins.hold));
                    f.writeU8(uint8_t(ins.decay));
                    f.writeU8((ins.flags & InstrFlagNoMidiNoteOff) != 0);
                    f.writeS8(int8_t(ins.fineTune));
                    f.writeU8(ins.checkFreq());
                    uint8_t iflags = (d && d->loop) ? kMmdInstrLoop : 0;
                    if (ins.flags & InstrFlagExtPreset)
                        iflags |= kMmdInstrExtPreset;
                    if (ins.flags & InstrFlagDisabled)
                        iflags |= kMmdInstrDisabled;
                    if (d && d->pingPong)
                        iflags |= kMmdInstrPingPong;
                    f.writeU8(iflags);
                    f.writeBE16(uint16_t(ins.midiProgram));
                    f.writeU8(0);
                    f.writeU8(0);
                    f.writeBE32(d ? uint32_t(d->loopStart) : 0u);
                    f.writeBE32(d ? uint32_t(d->loopEnd - d->loopStart) : 0u);
                    f.writeU8(uint8_t(ins.volume));
                    // GM sub-songs: port 254 = "the GM port" (config 2700).
                    if (ss.flags & 0x10)
                        f.writeU8(254);
                    else
                        f.writeU8(uint8_t(ins.outputPort));
                    f.writeLE32s(ins.midiBank);   // native order (MED quirk)
                    f.writeBE32(uint32_t(ins.defaultFreq));   // port: the exact rate
                }
            }

            // InstrInfo: names of the used instruments, 42 bytes each.
            exp.iinfo = numInstr ? uint32_t(fileOfs) : 0;
            exp.iExtEntries = uint16_t(numInstr);
            exp.iExtEntrsz = uint16_t(kMmdInstrInfoSize);
            if (numInstr) {
                fileOfs += int32_t(kMmdInstrInfoSize * numInstr);
                for (uint32_t i = 0; i < numInstr; ++i) {
                    char name[kMmdInstrInfoSize] = {};
                    if (used[i])
                        copyName(name, sizeof name, song.instruments[i].name);
                    f.write(name, int32_t(kMmdInstrInfoSize));
                }
            }
            mmd::padToEven(f, fileOfs);

            // The annotation as MMDInfo type 1, CRs dropped.
            const char* text = song.getAnnotation().c_str();
            if (*text) {
                exp.mmdinfo = uint32_t(fileOfs);
                uint32_t count = 1;
                for (const char* p = text; *p; ++p) {
                    if (*p != '\r')
                        ++count;
                }
                MmdInfo info;
                info.type = MmdInfo::kTypeText;
                info.length = count;
                info.write(f);
                int32_t k = fileOfs + int32_t(MmdInfo::kSize);
                for (const char* p = text; *p; ++p) {
                    if (*p != '\r') {
                        f.writeU8(uint8_t(*p));
                        ++k;
                    }
                }
                f.writeU8(0);
                fileOfs = k + 1;
            }
            mmd::padToEven(f, fileOfs);
        }

        if (!ss.name.empty() && ss.name[0]) {
            exp.songname = uint32_t(fileOfs);
            const uint32_t len = writeCStringZ(f, ss.name);
            fileOfs += int32_t(len);
            exp.songnamelen = len;
        }
        mmd::padToEven(f, fileOfs);

        if (!ss.midiDumps.empty())
            exp.dumps = uint32_t(writeMidiDumps(f, fileOfs, ss));

        // MIDI controller commands 0x31..0x3F, when any is defined.
        bool anyCmd3x = false;
        for (const MidiCmdDef& c : ss.midiCmd3x) {
            if (c.type || c.number)
                anyCmd3x = true;
        }
        if (anyCmd3x) {
            MmdMidiCmd3x c3;
            c3.numOfSettings = MaxMidiCmd3x;
            c3.ctrlrTypes = uint32_t(fileOfs);
            for (const MidiCmdDef& c : ss.midiCmd3x)
                f.writeU8(uint8_t(c.type));
            fileOfs += MaxMidiCmd3x;
            mmd::padToEven(f, fileOfs);
            c3.ctrlrNumbers = uint32_t(fileOfs);
            for (const MidiCmdDef& c : ss.midiCmd3x)
                f.writeBE16(uint16_t(c.number));
            fileOfs += 2 * MaxMidiCmd3x;
            exp.mmdcmd3x = uint32_t(fileOfs);
            c3.write(f);
            fileOfs += int32_t(MmdMidiCmd3x::kSize);
        }

        // Track info: names, then a tag list per track, then the table.
        // (MED's arrays had 64 entries; more tracks overran them.)
        const int numTracks = std::min(ss.maxNumTracks(), MaxTracks);
        std::array<uint32_t, MaxTracks> trkOfs{};
        std::array<uint32_t, MaxTracks> trkLen{};
        for (int t = 0; t < numTracks; ++t) {
            const std::string& nm = ss.trackName[size_t(t)];
            if (!nm.empty() && nm[0]) {
                trkOfs[size_t(t)] = uint32_t(fileOfs);
                trkLen[size_t(t)] = writeCStringZ(f, nm);
                fileOfs += int32_t(trkLen[size_t(t)]);
            } else {
                trkOfs[size_t(t)] = 0;
            }
        }
        mmd::padToEven(f, fileOfs);
        bool anyTrackInfo = false;
        for (int t = 0; t < numTracks; ++t) {
            uint32_t tags = 0;
            if (trkOfs[size_t(t)]) {
                tags = uint32_t(fileOfs);
                f.writeBE32(kMmdTrkTagName);
                f.writeBE32(trkOfs[size_t(t)]);
                f.writeBE32(kMmdTrkTagNameLen);
                f.writeBE32(trkLen[size_t(t)]);
                fileOfs += 16;
            }
            const uint8_t group = ss.mixGroups ? ss.mixGroups->trackGroup[size_t(t)] : 0;
            if (group) {
                if (!tags)
                    tags = uint32_t(fileOfs);
                f.writeBE32(kMmdTrkTagFxGroup);
                f.writeBE32(group);
                fileOfs += 8;
            }
            if (tags) {
                f.writeBE32(kMmdTagEnd);
                fileOfs += 4;
            }
            trkOfs[size_t(t)] = tags;
            if (tags)
                anyTrackInfo = true;
        }
        if (numTracks > 0 && anyTrackInfo) {
            exp.trackinfoOfs = uint32_t(fileOfs);
            fileOfs += 4 * numTracks;
            for (int t = 0; t < numTracks; ++t)
                f.writeBE32(trkOfs[size_t(t)]);
        }

        // Mix group (effect) info: names of groups 1.., tag lists, table.
        const uint32_t numGroups = ss.mixGroups ? uint32_t(ss.mixGroups->count()) : 0;
        std::vector<uint32_t> grpOfs(numGroups);
        std::vector<uint32_t> grpLen(numGroups);
        for (uint32_t g = 1; g < numGroups; ++g) {
            const MixGroup* grp = ss.mixGroups->group(g);
            if (grp && !grp->name.empty() && grp->name[0]) {
                grpOfs[g] = uint32_t(fileOfs);
                grpLen[g] = writeCStringZ(f, grp->name);
                fileOfs += int32_t(grpLen[g]);
            } else {
                grpOfs[g] = 0;
            }
        }
        mmd::padToEven(f, fileOfs);
        bool anyFxInfo = false;
        for (uint32_t g = 0; g < numGroups; ++g) {
            const MixGroup& grp = *ss.mixGroups->group(g);
            uint32_t tags = 0;
            if (grpOfs[g]) {
                tags = uint32_t(fileOfs);
                f.writeBE32(kMmdFxTagGroupName);
                f.writeBE32(grpOfs[g]);
                f.writeBE32(kMmdFxTagGroupNameLen);
                f.writeBE32(grpLen[g]);
                fileOfs += 16;
            }
            if (grp.effectType) {
                if (!tags)
                    tags = uint32_t(fileOfs);
                f.writeBE32(kMmdFxTagType);
                f.writeBE32(uint32_t(grp.effectType));
                fileOfs += 8;
            }
            if (grp.delayMs != 300) {
                if (!tags)
                    tags = uint32_t(fileOfs);
                f.writeBE32(kMmdFxTagEchoLen);
                f.writeBE32(grp.delayMs);
                fileOfs += 8;
            }
            if (grp.echoLevel != 2) {
                if (!tags)
                    tags = uint32_t(fileOfs);
                f.writeBE32(kMmdFxTagEchoDepth);
                f.writeBE32(grp.echoLevel);
                fileOfs += 8;
            }
            if (grp.stereoSep) {
                if (!tags)
                    tags = uint32_t(fileOfs);
                f.writeBE32(kMmdFxTagStereoSep);
                f.writeBE32(uint32_t(int32_t(grp.stereoSep)));
                fileOfs += 8;
            }
            if (tags) {
                f.writeBE32(kMmdTagEnd);
                fileOfs += 4;
            }
            grpOfs[g] = tags;
            if (tags)
                anyFxInfo = true;
        }
        if (anyFxInfo) {
            exp.effectinfoOfs = uint32_t(fileOfs);
            fileOfs += int32_t(4 * numGroups);
            for (uint32_t ofs : grpOfs)
                f.writeBE32(ofs);
        }

        // MMD0exp and its tag list (number of mix groups); the 76-byte
        // struct is counted as 80 (see Mmd0Exp).
        ++m;
        hdr.expdata = uint32_t(fileOfs);
        const int32_t nextModField = m < numModules ? fileOfs : 0;
        exp.write(f);
        int32_t pos = fileOfs + int32_t(Mmd0Exp::kSaverAdvance);
        if (numGroups > 1) {
            f.writeBE32(kMmdExpTagNumFxGroups);
            f.writeBE32(numGroups);
            pos += 8;
        }
        f.writeBE32(kMmdTagEnd);
        pos += 4;
        fileOfs = pos;
        if (nextModField) {
            f.seek(nextModField);   // MMD0exp::nextmod
            f.writeBE32(uint32_t(pos));
        }
        f.seek(hdrOfs);
        hdr.write(f);
        f.seek(fileOfs);
    }

    // MED gathered the mix groups' VST chunks inside the loop above, after
    // each module; the result does not depend on the file.
    const VstFxSidecar sidecar = VstFxSidecar::collect(song, allSubSongs);

    // Instrument data, word-aligned, and the pointer table.
    if (saveSamples && numInstr) {
        for (uint32_t i = 0; i < numInstr; ++i) {
            const Instrument& ins = song.instruments[i];
            const Sample* smp = song.samples[i].get();
            if (used[i] && (smp || ins.type == InstrumentType::Synth || ins.type == InstrumentType::HighLife ||
                            ins.type == InstrumentType::Vst)) {
                instrPtrs[i] = uint32_t(fileOfs);
                switch (ins.type) {
                case InstrumentType::Vst:
                    song.saveVstInstrChunk(f, i, true);
                    break;
                case InstrumentType::HighLife:
                    song.saveHighLifeInstrument(f, i, true);
                    break;
                case InstrumentType::Synth:
                    song.writeSynthInstr(f, i, true);
                    break;
                default:
                    writeSampleData(f, *smp, deltaMode, packMode);
                    break;
                }
                fileOfs = f.tell();
                mmd::padToEven(f, fileOfs);
            } else {
                instrPtrs[i] = 0;
            }
        }
        f.seek(smplarr);
        for (uint32_t ofs : instrPtrs)
            f.writeBE32(ofs);
    }

    // modlen of the first header.
    f.seekEnd();
    const int32_t size = f.tell();
    f.seek(4);
    f.writeBE32(uint32_t(size));

    // The .vstfx sidecar, or no stale one.
    const std::string sidecarPath = VstFxSidecar::pathFor(path);
    if (sidecar.hasChunks()) {
        MFile sf(sidecarPath, true, false, true);
        sidecar.write(sf);
    } else {
        std::error_code ec;
        std::filesystem::remove(sidecarPath, ec);
    }
}

} // namespace med
