#include "Formats/SmfLoader.h"

#include "Formats/FormatUtil.h"
#include "Formats/SmfReader.h"
#include "med/Config.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/Song.h"

#include <memory>
#include <vector>

namespace med {

namespace {

constexpr uint32_t kIdMTrk = 0x4D54726B;  // 'MTrk'

Block* blockAt(SubSong& ss, unsigned idx)
{
    return idx < ss.blocks.size() ? ss.blocks[idx].get() : nullptr;
}

} // namespace

// 0x4A21B0
void SmfLoader::ensureBlock(unsigned blockIdx, SubSong& ss)
{
    if (blockIdx < ss.blocks.size()) {
        Block* b = ss.blocks[blockIdx].get();
        if (b->numTracks != importTracks || b->numLines != importLines)
            b->resize(importLines, importTracks);
    }
    while (ss.blocks.size() < blockIdx + 1) {
        auto b = std::make_unique<Block>(importLines, importTracks, 1);
        Block* raw = b.get();
        ss.appendBlock(std::move(b));
        raw->markAllEmpty();
    }
}

// 0x4A22D0
bool SmfLoader::isTrackFree(int line, SubSong& ss, unsigned block, int track, int numLines)
{
    while (numLines) {
        --numLines;
        ensureBlock(block, ss);
        Block* b = blockAt(ss, block);
        const NoteCell& c = b->note(line, track);
        ++line;
        if (c.note != 0x81)
            return false;
        if (line >= b->numLines) {
            line = 0;
            ++block;
        }
    }
    return true;
}

// 0x4A2340
bool SmfLoader::placeNote(int line, SubSong& ss, uint8_t note, uint8_t instr, unsigned block, int track, int numLines)
{
    while (numLines) {
        --numLines;
        ensureBlock(block, ss);
        Block* b = blockAt(ss, block);
        NoteCell& c = b->note(line, track);
        c.note = note;
        ++line;
        c.instr = instr;
        note = 0;
        if (line >= b->numLines) {
            line = 0;
            ++block;
        }
    }
    if (track > maxTrack)
        maxTrack = track;
    return false;
}

// 0x4A23C0
void SmfLoader::placeCommand(unsigned block, SubSong& ss, int page, int line, unsigned track,
                             uint8_t cmd, uint8_t arg1, uint8_t arg2)
{
    Block* b = blockAt(ss, block);
    if (!page)
        return;
    if (page >= b->numCmdPages)
        b->setNumCmdPages(page);
    const int tracks = b->numTracks;
    if (track <= 0x40) {
        if (int(track) >= tracks)
            return;
        CmdCell& c = b->cmdPages[size_t(page - 1)][size_t(track + unsigned(line * tracks))];
        c.cmd = cmd;
        c.arg1 = arg1;
        c.arg2 = arg2;
        return;
    }
    // Channel-coded (track = -1 - channel): the first track from firstTrack
    // whose cell is empty or holds the same command; the channel + 1 goes
    // into that line's instrument byte. Other large values (127: tempo)
    // take the first such cell as is.
    for (int t = firstTrack; t < b->numTracks; ++t) {
        if (line >= b->numLines)
            continue;
        CmdCell& c = b->cmdPages[size_t(page - 1)][size_t(line * b->numTracks + t)];
        if ((!c.cmd && !(c.arg2 + (c.arg1 << 8))) || c.cmd == cmd) {
            if (track + 16 <= 0xF) {
                b->note(line, t).instr = uint8_t(-int8_t(track));
                if (!uint8_t(track))
                    continue;
            }
            c.cmd = cmd;
            c.arg1 = arg1;
            c.arg2 = arg2;
            return;
        }
    }
}

// 0x4A24A0
bool SmfLoader::addNote(int len, unsigned block, SubSong& ss, uint8_t status, uint8_t note, uint8_t vel, int line)
{
    if (len <= 0)
        len = 1;
    int track = firstTrack;
    if (firstTrack >= importTracks)
        return false;
    while (!isTrackFree(line, ss, block, track, len)) {
        if (++track >= importTracks)
            return false;
    }
    const bool result = placeNote(line, ss, uint8_t(note + 1), uint8_t((status & 0xF) + 1), block, track, len);
    if (!result && vel != 127) {
        placeCommand(block, ss, velPage, line, unsigned(track), 0x0C, vel, 0);
        return false;
    }
    return result;
}

// 0x4A2540. Called after the 'MThd' id was read. Settings: 2900 line
// offset, 2901 tracks, 2902..2909 / 2913 command pages (velocity, tempo,
// mod wheel, pan, program, volume, aftertouch, pitch bend, other CCs; 0 =
// not imported), 2910 lines per block, 2911 lines per beat, 2912 a new
// first track per MIDI track. Error strings 645-648 (header too short,
// SMPTE division, format > 1, > 128 tracks); status string 644.
void SmfLoader::load(Song& song, MFile& f)
{
    song.appendSubSong(true);
    SubSong* ss = song.curSubSong;
    int32_t firstTempo = 0;
    importLines = Config::getValue(2910);
    if (uint32_t(importLines) >= 10000)
        importLines = 64;
    importLinesPerBeat = Config::getValue(2911);
    const int lineOffset = int16_t(Config::getValue(2900));
    importTracks = Config::getValue(2901);
    velPage = Config::getValue(2902);
    tempoPage = Config::getValue(2903);
    modWheelPage = Config::getValue(2904);
    panPage = Config::getValue(2905);
    programPage = Config::getValue(2906);
    volumePage = Config::getValue(2907);
    aftertouchPage = Config::getValue(2908);
    pitchBendPage = Config::getValue(2909);
    otherCcPage = Config::getValue(2913);
    if (importTracks < 1 || importTracks > 64)
        importTracks = 64;
    ScopedStatus status(loadStr(644));

    const uint32_t hdrLen = f.readBE32();
    if (hdrLen < 6)
        throw OM_Error_File(loadStr(645), {});
    const uint16_t format = f.readBE16();
    const uint16_t numTracks = f.readBE16();
    const uint16_t division = f.readBE16();
    // MED divided by a zero division later (crash); refused with the SMPTE
    // message here.
    if ((division & 0x8000) || !division)
        throw OM_Error_File(loadStr(646), {});
    if (format > 1)
        throw OM_Error_File(loadStr(647), {});
    if (numTracks > 0x80)
        throw OM_Error_File(loadStr(648), {});
    if (hdrLen > 6)
        f.skip(int32_t(hdrLen - 6));

    // MED malloc'd each MTrk into g_smfTrackBuffers (0xDC88B0); an empty
    // track leaves its slot as it was.
    std::vector<std::vector<uint8_t>> buffers(numTracks);
    std::vector<uint32_t> lengths(numTracks, 0);
    for (unsigned t = 0; t < numTracks; ++t) {
        while (f.readBE32() != kIdMTrk)
            f.skip(int32_t(f.readBE32()));
        const uint32_t len = f.readBE32();
        if (len) {
            buffers[t].resize(len);
            lengths[t] = len;
            f.read(buffers[t].data(), int32_t(len));
            trackBuffers[t] = buffers[t].data();
        }
    }

    ensureBlock(0, *ss);
    blockAt(*ss, 0)->markAllEmpty();
    firstTrack = 0;
    maxTrack = 0;
    for (unsigned t = 0; t < numTracks; ++t) {
        const uint8_t* start = trackBuffers[t];
        const uint8_t* cursor = start;
        const uint8_t* end = start + lengths[t];
        int32_t tick = 0;
        importTick = 0;
        uint8_t rs = 0;
        if (cursor < end) {
            for (;;) {
                int32_t delta = 0;
                const uint8_t* data = nullptr;
                SmfReader::readEvent(&cursor, &rs, &delta, &data);
                importTick = delta + tick;
                const int line = lineOffset + int(uint32_t(importLinesPerBeat * (delta + tick)) / division);
                if (line >= 0) {
                    const unsigned block = unsigned(line / importLines);
                    const int l = line % importLines;
                    ensureBlock(block, *ss);
                    const uint8_t type = rs & 0xF0;
                    const unsigned chanTrack = unsigned(-1 - (rs & 0xF));
                    if (type == 0x90) {
                        if (data[1]) {
                            const int len = SmfReader::findNoteOff(cursor, rs, data[0], end);
                            addNote(int(uint32_t(importLinesPerBeat * len) / division), block, *ss, rs, data[0], data[1], l);
                        }
                    } else if (rs == 0xFF) {
                        if (data[0] == 0x51 && data[1] == 3) {
                            const int32_t us = data[4] | (data[3] << 8) | (data[2] << 16);
                            // MED divided by a zero tempo (crash): skipped.
                            const int32_t bpm = us ? 60000000 / us : 0;
                            if (uint32_t(bpm - 1) <= 0xEF) {
                                if (!firstTempo)
                                    firstTempo = bpm;
                                placeCommand(block, *ss, tempoPage, l, 0x7F, 0x0F, uint8_t(bpm), 0);
                            }
                        }
                    } else {
                        switch (type) {
                        case 0xB0:
                            switch (data[0]) {
                            case 1: placeCommand(block, *ss, modWheelPage, l, chanTrack, 0x04, data[1], 0); break;
                            case 7: placeCommand(block, *ss, volumePage, l, chanTrack, 0x17, data[1], 0); break;
                            case 10: placeCommand(block, *ss, panPage, l, chanTrack, 0x0E, data[1], 0); break;
                            default: placeCommand(block, *ss, otherCcPage, l, chanTrack, 0x00, data[0], data[1]); break;
                            }
                            break;
                        case 0xC0: {
                            Instrument* ins = song.instrument(rs & 0xF);
                            if (!ins->midiProgram)
                                ins->setMidiPreset(data[0] + 1);
                            placeCommand(block, *ss, programPage, l, chanTrack, 0x1C, uint8_t(data[0] + 1), 0);
                            break;
                        }
                        case 0xD0:
                            placeCommand(block, *ss, aftertouchPage, l, chanTrack, 0x0D, data[0], 0);
                            break;
                        case 0xE0: {
                            const int v = 2 * (data[0] | (data[1] << 7));
                            placeCommand(block, *ss, pitchBendPage, l, chanTrack, 0x13,
                                         uint8_t(uint16_t(v - 0x4000) >> 8), uint8_t(v));
                            break;
                        }
                        default:
                            break;
                        }
                    }
                }
                if (cursor >= end)
                    break;
                tick = importTick;
            }
        }
        if (Config::getValue(2912))
            firstTrack = maxTrack + 1;
    }

    // Instruments 1..16 become MIDI channels 1..16.
    for (int i = 0; i < 16; ++i) {
        Instrument* ins = song.instrument(unsigned(i));
        ins->setType(InstrumentType::Midi);
        ins->setMidiChannel(i + 1);
        ins->setVolume(127);
        ins->hold = 6;
    }
    for (int i = 0; i < 64; ++i)
        ss->setTrackVolume(i, 64);
    ss->appendSection(0);
    auto psOwned = std::make_unique<PlaySeq>();
    PlaySeq* ps = psOwned.get();
    ss->appendPlaySeq(std::move(psOwned));

    // Every block in order; free marks cleared; each block trimmed to its
    // last used track, but not below the previous block's last track with
    // an instrument + 1.
    int prevInstrTrack = 0;
    for (unsigned bi = 0; bi < ss->blocks.size(); ++bi) {
        int lastInstrTrack = 0;
        auto e = std::make_unique<PlaySeqEntry>();
        e->value = int32_t(bi);
        e->type = 0;
        ps->entries.push_back(std::move(e));
        Block* b = blockAt(*ss, bi);
        for (int j = 0; j < b->numTracks; ++j) {
            for (int k = 0; k < b->numLines; ++k) {
                NoteCell& c = b->note(k, j);
                if (c.note == 0x81)
                    c.note = 0;
                if (c.instr)
                    lastInstrTrack = j;
            }
        }
        const int tracks = b->numTracks;
        int last = tracks - 1;
        if (last > 0) {
            for (;;) {
                bool empty = true;
                for (int k = 0; k < b->numLines; ++k) {
                    const NoteCell& c = b->notes[size_t(last + k * tracks)];
                    if (c.note || c.instr) {
                        empty = false;
                        break;
                    }
                }
                if (!empty)
                    break;
                if (--last <= 0)
                    break;
            }
        }
        unsigned newTracks = unsigned(prevInstrTrack + 1);
        if (unsigned(last + 1) >= newTracks)
            newTracks = unsigned(last + 1);
        b->resize(0, int(newTracks));
        prevInstrTrack = lastInstrTrack;
    }
    ss->setSongVolume(64);
    ss->setBpmMode(1);
    ss->setTicksPerLine(6);
    ss->setLinesPerBeat(uint8_t(importLinesPerBeat));
    ss->setTempo(uint16_t(firstTempo ? firstTempo : 60));

    for (unsigned t = 0; t < numTracks; ++t)
        trackBuffers[t] = nullptr;
}

} // namespace med
