// MmdLoader::loadMMD (0x46C6E0): MMD0..MMD3 into a Song, including the
// multi-module chain and the post-conversions of old songs.
#include "med/MmdLoader.h"

#include "Formats/MmdChunkTable.h"
#include "Formats/MmdUtil.h"
#include "med/AppState.h"
#include "med/BinaryIO.h"
#include "med/Config.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/InstrPool.h"
#include "med/MFile.h"
#include "med/MidiSysexMsg.h"
#include "med/MixGroup.h"
#include "med/MmdFormat.h"
#include "med/MmdSampleHeader.h"
#include "med/ScanConvertOldVolToNew.h"
#include "med/ScanSongConvertTempo.h"
#include "med/ScanSongConvertToMixMode.h"
#include "med/Player.h"
#include "med/Song.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace med {

namespace {

// Per instrument, what the loader collects before the samples exist
// (MED: a 63 x 12-byte stack table): the loop flags from InstrExt and the
// loop range from MMD0sample (or InstrExt's long repeat), applied to the
// samples at the very end.
struct SampleLoopInfo {
    bool loop = false;          // +0
    bool pingPong = false;      // +1
    int32_t loopStart = 0;      // +4
    int32_t loopEnd = 0;        // +8
};

MixGroup* mixGroup(SubSong& ss, unsigned idx)
{
    return ss.mixGroups ? ss.mixGroups->group(idx) : nullptr;
}

// A command cell of an MMD block: commands 0x00 and 0x19 keep their
// argument in arg2 (MED's command table reads them from there), every
// other command in arg1.
void setCmdCell(CmdCell& c, uint8_t cmd, uint8_t arg)
{
    c.cmd = cmd;
    if (cmd == 0x19 || cmd == 0) {
        c.arg1 = 0;
        c.arg2 = arg;
    } else {
        c.arg1 = arg;
        c.arg2 = 0;
    }
}

} // namespace

// 0x46C6E0
void MmdLoader::loadMMD(MFile& f, Song& song, uint32_t mmdId)
{
    const uint8_t idByte = uint8_t(mmdId);   // '0'..'3'

    std::array<SampleLoopInfo, kMmdNumSamples> loops{};
    OM_Error_Multi warnings;                 // MED's MsgLog
    std::vector<std::string>& warn = warnings.messages;
    // MED's 512-byte stack buffer used for instrument, mix group and track
    // names (and as BlockInfo); kept across uses as in MED.
    std::array<char, 0x200> scratch{};
    // The MIDI dump name buffer: MED reused another stack buffer, so a dump
    // whose entry has no name (ext_len < 20) inherited whatever was there;
    // here the previous dump's name (or "").
    std::array<char, 21> dumpName{};

    ScopedStatus status(loadStr(300));
    f.seek(0);

    // The first module's header stays in headers[0]; every further module's
    // is read into headers[1]. So the module counter (extraSongs) and
    // smplarr always come from the first header (instruments are shared).
    std::array<Mmd0Header, 2> headers{};
    Mmd0Header* hdr = &headers[0];
    bool convertToMix = false;   // some module lacks the MIX flag
    bool eightChannel = false;   // some module is in old 8-channel mode
    uint32_t numSamples = 0;     // of the last module (<= 63)

    do {
        hdr->read(f);
        Mmd0SongTail mmd0{};
        Mmd2SongTail mmd2{};
        uint32_t numTrackInfos = 0;   // MMD2+: numtracks (<= 64)
        bool volHex = false;
        f.seek(int32_t(hdr->song));

        song.appendSubSong(true);
        song.setCurrentSubSong(song.curSubSongIndex + 1);
        SubSong& ss = *song.curSubSong;

        for (int j = 0; j < kMmdNumSamples; ++j) {
            Mmd0Sample smp;
            smp.read(f);
            loops[size_t(j)].loopStart = 2 * int32_t(smp.rep);
            loops[size_t(j)].loopEnd = 2 * (int32_t(smp.rep) + int32_t(smp.replen));
            Instrument& ins = song.instruments[size_t(j)];
            ins.setTranspose(int16_t(smp.strans));
            ins.setVolume(2u * smp.svol);
            if (smp.midich) {
                if (smp.midich == 0xFF)
                    smp.midich = 0;
                ins.setType(InstrumentType::Midi);
                ins.setMidiChannel(smp.midich);
                ins.setMidiPreset(smp.midipreset);
            }
        }

        if (idByte < '2') {
            // MMD0 / MMD1: MMD0song, one playing sequence of block numbers.
            mmd0.read(f);
            const MmdSongCommon& c = mmd0.common;
            numSamples = std::min<uint32_t>(c.numsamples, kMmdNumSamples);
            if (!(c.flags2 & kMmdFlag2Mix))
                convertToMix = true;
            volHex = (c.flags & kMmdFlagVolHex) != 0;
            if (c.flags & kMmdFlagSTSlide)
                ss.flags |= 2;
            if (c.flags & kMmdFlag8Channel)
                eightChannel = true;
            ss.setTempo(c.deftempo);
            ss.setTicksPerLine(c.tempo2);
            ss.setLinesPerBeat(uint8_t((c.flags2 & kMmdFlag2BMask) + 1));
            ss.setBpmMode((c.flags2 & kMmdFlag2Bpm) != 0);
            ss.playTranspose = c.playtransp;
            ss.setNumTracks(4);
            for (unsigned i = 0; i < 16; ++i)
                ss.setTrackVolume(int(i), c.trkvol[i]);
            ss.setSongVolume(c.mastervol);
            ss.appendSection(0);
            auto ps = std::make_unique<PlaySeq>();
            PlaySeq& seq = *ps;
            ss.appendPlaySeq(std::move(ps));
            for (uint32_t j = 0; j < mmd0.songlen; ++j) {
                // MED indexed its 256-byte stack copy with the 16-bit
                // songlen: entries past 256 came from the stack after it.
                const uint8_t blk = j < mmd0.playseq.size() ? mmd0.playseq[j] : 0;
                auto e = std::make_unique<PlaySeqEntry>();
                e->value = blk;
                e->type = 0;
                seq.entries.push_back(std::move(e));
            }
        } else {
            // MMD2 / MMD3: MMD2song.
            mmd2.read(f);
            const MmdSongCommon& c = mmd2.common;
            numSamples = std::min<uint32_t>(c.numsamples, kMmdNumSamples);
            if (!(c.flags2 & kMmdFlag2Mix))
                convertToMix = true;
            volHex = (c.flags & kMmdFlagVolHex) != 0;
            if (c.flags & kMmdFlagSTSlide)
                ss.flags |= 2;
            if (c.flags & kMmdFlag8Channel)
                eightChannel = true;
            if (mmd2.flags3 & kMmdFlag3Stereo)
                ss.flags |= 4;
            if (mmd2.flags3 & kMmdFlag3FreePan)
                ss.setFlag8(true);
            if (mmd2.flags3 & kMmdFlag3GM)
                ss.setFlag10(true);
            ss.setTempo(c.deftempo);
            ss.setTicksPerLine(c.tempo2);
            ss.setLinesPerBeat(uint8_t((c.flags2 & kMmdFlag2BMask) + 1));
            ss.setBpmMode((c.flags2 & kMmdFlag2Bpm) != 0);
            ss.playTranspose = c.playtransp;
            ss.setNumTracks(mmd2.channels ? mmd2.channels : 4u);
            ss.setMasterVolume(mmd2.voladj ? int16_t(mmd2.voladj) : int16_t(100));

            // The first mix group's echo (MED wrote through a null group
            // pointer if there was none; the master group always exists).
            MixGroup* g0 = mixGroup(ss, 0);
            const int echoType = (mmd2.mixEchoType >= 1 && mmd2.mixEchoType <= 4) ? mmd2.mixEchoType : 0;
            if (g0)
                g0->setEchoType(echoType);
            if (g0 && uint8_t(mmd2.mixEchoDepth - 1) <= 5)
                g0->echoLevel = mmd2.mixEchoDepth;
            if (g0 && mmd2.mixEchoLen)
                g0->delayMs = mmd2.mixEchoLen;
            if (g0 && uint8_t(mmd2.mixStereoSep + 4) <= 8)
                g0->stereoSep = mmd2.mixStereoSep;

            // Track volumes and pans: MED seeked even when the offsets are 0.
            numTrackInfos = std::min<uint32_t>(mmd2.numtracks, 64);
            f.seek(int32_t(mmd2.trackvols));
            for (uint32_t k = 0; k < numTrackInfos; ++k)
                ss.setTrackVolume(int(k), f.readU8());
            ss.setSongVolume(c.mastervol);
            f.seek(int32_t(mmd2.trackpans));
            for (uint32_t k = 0; k < numTrackInfos; ++k)
                ss.setTrackPan(int(k), f.readS8());

            f.seek(int32_t(mmd2.sectiontable));
            for (uint32_t k = 0; k < mmd2.songlen; ++k)
                ss.appendSection(f.readBE16());

            f.seek(int32_t(mmd2.playseqtable));
            const std::vector<uint32_t> pseqs = readU32Table(f, mmd2.numpseqs);
            for (uint32_t j = 0; j < mmd2.numpseqs; ++j) {
                auto ps = std::make_unique<PlaySeq>();
                PlaySeq& seq = *ps;
                ss.appendPlaySeq(std::move(ps));
                f.seek(int32_t(pseqs.at(j)));
                char name[32];
                f.read(name, 32);
                name[31] = 0;
                const uint32_t cmdOfs = f.readBE32();
                f.skip(4);
                seq.setName(mmd::cString(name, 32));
                for (uint16_t n = f.readBE16(); n; --n) {
                    const uint16_t blk = f.readBE16();
                    if (blk < 0x8000) {   // entries >= 0x8000 are dropped
                        auto e = std::make_unique<PlaySeqEntry>();
                        e->value = blk;
                        e->type = 0;
                        seq.entries.push_back(std::move(e));
                    }
                }
                if (!cmdOfs)
                    continue;

                // PSeqCmd list: {offset, cmd, extra count, extra bytes}, ended
                // by {0xFFFF, 0, 0}. MED quirk kept: for an offset with no
                // entry, the extra bytes are not skipped (the next command is
                // read from them).
                f.seek(int32_t(cmdOfs));
                for (;;) {
                    const uint16_t ofs = f.readBE16();
                    const uint8_t cmd = f.readU8();
                    const uint8_t extra = f.readU8();
                    if (ofs == kPSeqCmdEndOffset && !cmd && !extra)
                        break;
                    PlaySeqEntry* e = ofs < seq.entries.size() ? seq.entries[ofs].get() : nullptr;
                    if (!e)
                        continue;
                    if (cmd == kPSeqCmdStop) {
                        e->type = 1;
                        e->value = 0;
                        if (extra)
                            f.skip(extra);
                    } else if (cmd == kPSeqCmdPosJump) {
                        const uint16_t pos = f.readBE16();
                        e->type = 2;
                        e->value = pos;
                        if (extra > 2)
                            f.skip(extra - 2);
                    } else if (extra) {
                        f.skip(extra);
                    }
                }
            }
        }

        // ---- blocks
        f.seek(int32_t(hdr->blockarr));
        const uint32_t numBlocks = idByte > '1' ? mmd2.numblocks : mmd0.numblocks;
        const std::vector<uint32_t> blockPtrs = readU32Table(f, numBlocks);
        if (idByte == '0') {
            // MMD0: 3-byte cells, one command page, no BlockInfo, no volume
            // conversion.
            for (uint32_t j = 0; j < numBlocks; ++j) {
                f.seek(int32_t(blockPtrs.at(j)));
                const int tracks = f.readU8();
                const int lines = f.readU8() + 1;
                auto bp = std::make_unique<Block>(lines, tracks, 1);
                Block& b = *bp;
                song.curSubSong->appendBlock(std::move(bp));
                for (int line = 0; line < lines; ++line) {
                    for (int trk = 0; trk < tracks; ++trk) {
                        uint8_t c[3];
                        f.read(c, 3);
                        NoteCell& n = b.note(line, trk);
                        n.note = c[0] & 0x3F;
                        // Instrument bits: 0x80 and 0x40 of byte 0 are bits
                        // 4 and 5, the high nibble of byte 1 bits 0..3
                        // (MED's expression, kept as it is).
                        n.instr = uint8_t(uint8_t((c[0] & 0x40) | (uint8_t((c[0] & 0x87) | (c[1] >> 1)) >> 2)) >> 1);
                        CmdCell& cc = b.cmd(0, line, trk);
                        if (c[1] & 0xF) {
                            cc.cmd = c[1] & 0xF;
                            cc.arg1 = c[2];
                            cc.arg2 = 0;
                        } else {
                            cc.cmd = 0;
                            cc.arg1 = 0;
                            cc.arg2 = c[2];
                        }
                    }
                }
            }
        } else {
            for (uint32_t j = 0; j < numBlocks; ++j) {
                f.seek(int32_t(blockPtrs.at(j)));
                int tracks = f.readBE16();
                const int lines = f.readBE16() + 1;
                const uint32_t infoOfs = f.readBE32();
                int extraTracks = 0;
                if (tracks > 64) {
                    extraTracks = tracks - 64;
                    tracks = 64;
                    mmd::addUnique(warn, loadStr(246));
                }
                MmdBlockInfo bi;
                if (infoOfs) {
                    const int32_t pos = f.tell();
                    f.seek(int32_t(infoOfs));
                    bi.read(f);
                    f.seek(pos);
                }
                auto bp = std::make_unique<Block>(lines, tracks, 1);
                Block& b = *bp;
                song.curSubSong->appendBlock(std::move(bp));
                for (int line = 0; line < lines; ++line) {
                    for (int trk = 0; trk < tracks; ++trk) {
                        uint8_t c[4];
                        f.read(c, 4);
                        NoteCell& n = b.note(line, trk);
                        if (c[0] <= 0x84)   // higher note bytes are dropped
                            n.note = c[0];
                        n.instr = c[1];
                        setCmdCell(b.cmd(0, line, trk), c[2], c[3]);
                    }
                    if (extraTracks)
                        f.skip(4 * extraTracks);
                }

                if (infoOfs) {
                    if (bi.blockname && bi.blocknamelen) {
                        f.seek(int32_t(bi.blockname));
                        b.setName(mmd::readCString(f, bi.blocknamelen));
                    }
                    if (bi.pagetable) {
                        // Extra command pages: {cmd, arg} per cell.
                        f.seek(int32_t(bi.pagetable));
                        const int numPages = f.readBE16();
                        b.setNumCmdPages(numPages + 1);
                        f.readBE16();
                        const std::vector<uint32_t> pages = readU32Table(f, unsigned(numPages));
                        for (int p = 0; p < numPages; ++p) {
                            f.seek(int32_t(pages.at(size_t(p))));
                            for (int line = 0; line < lines; ++line) {
                                for (int trk = 0; trk < tracks; ++trk) {
                                    const uint8_t cmd = f.readU8();
                                    const uint8_t arg = f.readU8();
                                    setCmdCell(b.cmd(p + 1, line, trk), cmd, arg);
                                }
                            }
                        }
                    }
                    if (bi.cmdexttable) {
                        // Second argument byte of every page's cells.
                        f.seek(int32_t(bi.cmdexttable));
                        const std::vector<uint32_t> ext = readU32Table(f, unsigned(b.numCmdPages));
                        for (int p = 0; p < b.numCmdPages; ++p) {
                            f.seek(int32_t(ext.at(size_t(p))));
                            for (int line = 0; line < lines; ++line) {
                                for (int trk = 0; trk < tracks; ++trk) {
                                    CmdCell& cc = b.cmd(p, line, trk);
                                    const uint8_t v = f.readU8();
                                    if (!cc.cmd || cc.cmd == 0x19)
                                        cc.arg1 = v;
                                    else
                                        cc.arg2 = v;
                                }
                            }
                        }
                    }
                }

                ScanConvertOldVolToNew conv(volHex);
                for (int trk = 0; trk < b.numTracks; ++trk)
                    conv.scanRange(b, trk, 0, trk, b.numLines - 1);
            }
        }

        if (!hdr->expdata) {
            // MED quirk: without MMD0exp, the CURRENT instrument's sample
            // gets its loop flag from its loop length. The samples are not
            // loaded yet, so this sees whatever the song had (MED crashed on
            // a null sample).
            Sample* smp = song.instruments[size_t(song.curInstrument)].sample();
            if (smp && smp->data && smp->data->loopEnd - smp->data->loopStart > 2)
                smp->detach().setLoopOn(true);
            continue;
        }

        // ---- MMD0exp
        f.seek(int32_t(hdr->expdata));
        Mmd0Exp exp;
        exp.read(f);
        MmdChunkTable expTags(f);

        // InstrExt: whatever prefix the entry size covers.
        const uint32_t numExt = std::min<uint32_t>(exp.sExtEntries, kMmdNumSamples);
        const uint16_t extSize = exp.sExtEntrsz;
        for (uint32_t j = 0; j < numExt; ++j) {
            f.seek(int32_t(exp.expSmp + j * extSize));
            Instrument& ins = song.instruments[j];
            SampleLoopInfo& sl = loops[j];
            if (extSize >= 2) {
                const uint8_t hold = f.readU8();
                ins.hold = hold <= 0x80 ? hold : 128;
                const uint8_t decay = f.readU8();
                ins.decay = decay <= 0x80 ? decay : 128;
            }
            if (extSize >= 4) {
                if (f.readU8())
                    ins.flags |= InstrFlagNoMidiNoteOff;
                else
                    ins.flags &= ~uint32_t(InstrFlagNoMidiNoteOff);
                ins.setFineTune(f.readS8());
            }
            uint8_t pitch = 0;
            if (extSize < 8) {
                sl.loop = sl.loopEnd - sl.loopStart > 2;
            } else {
                // "BBW": default pitch, instrument flags, long MIDI preset
                // (read, not used).
                pitch = f.readU8();
                const uint8_t iflags = f.readU8();
                f.readBE16();
                ins.setDefaultPitchFromNote(pitch);
                sl.loop = (iflags & kMmdInstrLoop) != 0;
                sl.pingPong = (iflags & kMmdInstrPingPong) != 0;
                if (iflags & kMmdInstrExtPreset)
                    ins.flags |= InstrFlagExtPreset;
                else
                    ins.flags &= ~uint32_t(InstrFlagExtPreset);
                if (iflags & kMmdInstrDisabled)
                    ins.flags |= InstrFlagDisabled;
                else
                    ins.flags &= ~uint32_t(InstrFlagDisabled);
            }
            if (extSize >= 18) {
                f.readU8();   // output device
                f.readU8();   // reserved
                const uint32_t rep = f.readBE32();
                const uint32_t replen = f.readBE32();
                sl.loopStart = int32_t(rep);
                sl.loopEnd = int32_t(rep + replen);
            }
            if (extSize >= 19) {
                const uint8_t vol = f.readU8();
                ins.setVolume(vol >= 0x7F ? 127u : vol);
            }
            unsigned port;
            if (extSize < 20) {
                port = unsigned(Config::getValue(cfg::MIDISettingsOldPort));
            } else {
                const uint8_t p = f.readU8();
                if (p < 0x80)
                    port = p;
                else if (p == 254)
                    port = unsigned(Config::getValue(cfg::MIDISettingsGMPort));
                else
                    port = unsigned(Config::getValue(cfg::MIDISettingsOldPort));
            }
            ins.setOutputPort(port);
            if (extSize >= 24)
                ins.setMidiBank(f.readLE32s());   // native order (MED quirk)
            if (extSize >= MmdInstrExt::kSize) {
                // Port: the exact default rate, which the note above rounds.
                // Ignored when it isn't what the note was made from (an
                // entry some other program extended or edited).
                const uint32_t hz = f.readBE32();
                const Player* p = app().player.get();
                if (hz && hz <= 0x7FFFFFFF && p && p->freqToNote(hz, nullptr) == pitch)
                    ins.setDefaultFreq(int(hz));
            }
        }

        // InstrInfo: names.
        const uint32_t numInfo = std::min<uint32_t>(exp.iExtEntries, kMmdNumSamples);
        for (uint32_t i = 0; i < numInfo; ++i) {
            f.seek(int32_t(exp.iinfo + i * exp.iExtEntrsz));
            if (exp.iExtEntrsz >= kMmdInstrNameLen) {
                f.read(scratch.data(), int32_t(kMmdInstrNameLen));
                song.instruments[i].setName(mmd::cString(scratch.data(), kMmdInstrNameLen));
            }
        }

        if (exp.songname) {
            f.seek(int32_t(exp.songname));
            ss.setName(mmd::readCString(f, exp.songnamelen));
        }

        if (exp.dumps) {
            f.seek(int32_t(exp.dumps));
            uint32_t numDumps = f.readBE16();
            if (numDumps > kMmdMaxDumps)
                numDumps = kMmdMaxDumps;
            f.readBE16();
            f.readBE32();
            const std::vector<uint32_t> dumps = readU32Table(f, numDumps);
            for (uint32_t i = 0; i < numDumps; ++i) {
                dumpName[20] = 0;
                f.seek(int32_t(dumps.at(i)));
                const uint32_t len = f.readBE32();
                const uint32_t dataOfs = f.readBE32();
                if (f.readBE16() >= kMmdDumpNameLen)
                    f.read(dumpName.data(), int32_t(kMmdDumpNameLen));
                auto d = std::make_unique<MidiDump>(len);
                midiSysexSetName(*d, mmd::cString(dumpName.data(), dumpName.size()));
                f.seek(int32_t(dataOfs));
                for (uint32_t k = 0; k < len; ++k)
                    d->setByte(k, f.readU8());
                ss.appendMidiMessage(std::move(d));
            }
        }

        // Old 8-channel mode: one more track for every unsplit channel pair.
        if (eightChannel) {
            for (unsigned i = 0; i < 4; ++i) {
                if (!exp.channelsplit[i])
                    ss.setNumTracks(unsigned(ss.numTracks + 1));
            }
        }

        if (exp.annotxt) {
            f.seek(int32_t(exp.annotxt));
            song.name = mmd::readCString(f, exp.annolen);
        }

        if (exp.mmdcmd3x) {
            f.seek(int32_t(exp.mmdcmd3x));
            MmdMidiCmd3x c3;
            c3.read(f);
            const uint32_t n = std::min<uint32_t>(c3.numOfSettings, MaxMidiCmd3x);
            if (c3.ctrlrTypes) {
                f.seek(int32_t(c3.ctrlrTypes));
                for (uint32_t i = 0; i < n; ++i) {
                    const uint8_t t = f.readU8();
                    if (t < 9)
                        ss.midiCmd3x[i].type = t;
                }
            }
            if (c3.ctrlrNumbers) {
                f.seek(int32_t(c3.ctrlrNumbers));
                for (uint32_t i = 0; i < n; ++i) {
                    const uint16_t num = f.readBE16();
                    if (num < 0x4000)
                        ss.midiCmd3x[i].number = num;
                }
            }
        }

        if (exp.mmdinfo) {
            f.seek(int32_t(exp.mmdinfo));
            MmdInfo info;
            info.read(f);
            if (info.type == MmdInfo::kTypeText) {
                // The annotation: LF on disk, CR LF in memory.
                const std::string text = mmd::readCString(f, info.length);
                std::string out;
                out.reserve(text.size() + size_t(std::count(text.begin(), text.end(), '\n')));
                for (char ch : text) {
                    if (ch == '\n')
                        out += '\r';
                    out += ch;
                }
                song.annotation = out;
            }
        }

        // Mix groups beyond the master (tag 1 = their total count).
        if (expTags.getOffsetOr(kMmdExpTagNumFxGroups, 1) > 1) {
            const uint32_t n = expTags.getOffset(kMmdExpTagNumFxGroups);
            if (n > 1 && ss.mixGroups) {
                for (uint32_t k = n - 1; k; --k)
                    ss.mixGroups->addGroup(std::string());
            }
        }

        if (exp.effectinfoOfs) {
            f.seek(int32_t(exp.effectinfoOfs));
            const uint32_t numGroups = ss.mixGroups ? uint32_t(ss.mixGroups->count()) : 0;
            const std::vector<uint32_t> tbl = readU32Table(f, numGroups);
            for (uint32_t g = 0; g < numGroups; ++g) {
                if (!tbl.at(g))
                    continue;
                f.seek(int32_t(tbl[g]));
                MmdChunkTable tags(f);
                MixGroup* grp = mixGroup(ss, g);
                if (tags.markUsed(kMmdFxTagGroupName) && tags.markUsed(kMmdFxTagGroupNameLen)) {
                    tags.seekTo(kMmdFxTagGroupName);
                    const uint32_t len = std::min<uint32_t>(tags.getOffset(kMmdFxTagGroupNameLen), 80);
                    f.read(scratch.data(), int32_t(len));
                    scratch[79] = 0;
                    grp->setName(mmd::cString(scratch.data(), 80));
                }
                uint32_t type = tags.getOffsetOr(kMmdFxTagType, 0);
                if (type > 4)
                    type = 0;
                grp->setEchoType(int(type));
                grp->delayMs = uint16_t(tags.getOffsetOr(kMmdFxTagEchoLen, 300));
                grp->echoLevel = uint8_t(tags.getOffsetOr(kMmdFxTagEchoDepth, 2));
                grp->stereoSep = int8_t(tags.getOffsetOr(kMmdFxTagStereoSep, 0));
                tags.checkUnused(warn);
            }
        }

        if (exp.trackinfoOfs) {
            f.seek(int32_t(exp.trackinfoOfs));
            const std::vector<uint32_t> tbl = readU32Table(f, numTrackInfos);
            for (uint32_t t = 0; t < numTrackInfos; ++t) {
                if (!tbl.at(t))
                    continue;
                f.seek(int32_t(tbl[t]));
                MmdChunkTable tags(f);
                if (tags.markUsed(kMmdTrkTagName) && tags.markUsed(kMmdTrkTagNameLen)) {
                    tags.seekTo(kMmdTrkTagName);
                    const uint32_t len = std::min<uint32_t>(tags.getOffset(kMmdTrkTagNameLen), 81);
                    f.read(scratch.data(), int32_t(len));
                    scratch[81] = 0;
                    ss.setTrackName(int(t), mmd::cString(scratch.data(), 82));
                }
                const uint32_t group = tags.getOffset(kMmdTrkTagFxGroup);
                if (ss.mixGroups)
                    ss.mixGroups->setTrackGroup(int(t), group);
                tags.checkUnused(warn);
            }
        }

        // Next module (MMD0exp::nextmod), read into the second header.
        f.seek(int32_t(exp.nextmod));
        hdr = &headers[1];
    } while (headers[0].extraSongs-- != 0);

    // ---- instrument data (smplarr of the FIRST header)
    const uint32_t smplarr = headers[0].smplarr;
    if (smplarr) {
        if (numSamples) {
            f.seek(int32_t(smplarr));
            const std::vector<uint32_t> ptrs = readU32Table(f, numSamples);
            for (uint32_t i = 0; i < numSamples; ++i) {
                const uint32_t ofs = ptrs.at(i);
                debugTrace("Reading sample %d at offset %d\n", int(i), int(ofs));
                if (!ofs)
                    continue;
                {
                    // MED: StatusMsg::setText(sprintf(string 306, i + 1)).
                    char text[400];
                    std::snprintf(text, sizeof text, loadStr(306).c_str(), int(i + 1));
                    host().popStatus();
                    host().pushStatus(text);
                }
                f.seek(int32_t(ofs));
                MmdSampleHeader sh(f, warn);
                sh.dump();
                if (sh.type == kMmdTypeVsti) {
                    debugTrace("Reading Vsti data\n");
                    song.loadVstiInstrument(i, f);
                } else if (sh.type == kMmdTypeHighLife) {
                    debugTrace("Reading HighLife data\n");
                    song.loadHighLifeInstrument(i, f);
                } else if (sh.type >= 0) {
                    debugTrace("Reading plain sample\n");
                    song.setInstrumentSample(int(i), sh.readSampleData(f));
                } else if (sh.type == kMmdTypeSynth || sh.type == kMmdTypeHybrid) {
                    debugTrace("Reading synth sound\n");
                    song.loadSynthInstrument(i, f, true, sh.type == kMmdTypeHybrid);
                }
            }
        }
    } else {
        // No instrument data in the file: named instruments come from the
        // instrument pool. loadByName returns true when it failed.
        bool failed = false;
        for (uint32_t i = 0; i < numSamples; ++i) {
            Instrument& ins = song.instruments[i];
            if (ins.type != InstrumentType::Midi && !ins.name.empty() && app().instrPool &&
                app().instrPool->loadByName(&song, int(i), ins.name, true))
                failed = true;
        }
        if (failed)
            mmd::addUnique(warn, loadStr(524));
    }

    if (convertToMix) {
        ScanSongConvertToMixMode conv;
        conv.run(song, idByte == '0');
    }
    if (eightChannel) {
        ScanSongConvertTempo conv;
        conv.scan(song);
    }

    // Loop ranges and flags onto the samples now that they exist.
    for (uint32_t i = 0; i < numSamples; ++i) {
        Sample* smp = song.samples[i].get();
        if (!smp)
            continue;
        SampleData& d = smp->detach();
        d.setRange(loops[i].loopStart, loops[i].loopEnd);
        d.setLoopOn(loops[i].loop);
        d.setPingPong(loops[i].pingPong);
    }

    // MED: OM_Error_Multi::report(hWnd) (caption 283), nothing when empty.
    if (warnings.showsMessage())
        host().messageBox(warnings.message(), loadStr(warnings.captionId()));
}

} // namespace med
