#include "med/SmfWriter.h"

#include "med/Song.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace med {

namespace {

// g_smfHeaderMetaEvents and the data after it (0xD57AFC..0xD57B19).
// Key signature FF 59 02 sf mi (sf patched to 0 before writing).
uint8_t g_keySignature[5] = {0xFF, 0x59, 0x02, 0x00, 0x00};
// Time signature FF 58 04 nn dd cc bb: 4/4 (patched), cc = ticks per beat.
uint8_t g_timeSignature[7] = {0xFF, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08};
// MThd: format 1 (as MED's data says), 1 track, division patched.
uint8_t g_mthd[14] = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 1, 0, 0x30};
// "MTrk" and a zero length, patched at offset 18 at the end (0xB5FF2C).
constexpr uint8_t kMtrk[8] = {'M', 'T', 'r', 'k', 0, 0, 0, 0};
// End of track (0xB5FF28).
constexpr uint8_t kEndOfTrack[3] = {0xFF, 0x2F, 0x00};

// One track's export state, MED's 20-byte record.
struct TrackState {
    uint8_t note = 0;        // +0  last note of the track
    uint8_t sounding = 0;    // +1  MIDI note to turn off (0 none; > 0x7F none, cleared on use)
    uint8_t instr = 0;       // +2  0-based instrument
    uint8_t channel = 0;     // +3  0-based MIDI channel
    int32_t holdCount = 0;   // +4  ticks until note-off (< 0 none)
    uint16_t hold = 0;       // +8  instrument hold (cmd 08 sets it)
    uint16_t transpose = 0;  // +10 instrument transpose (stored only)
    int32_t volume = 0;      // +12 instrument volume (cmd 0C sets it)
    uint8_t pending[3] = {0xFF, 0, 0};  // +16 note-on sent at tick 0 (0xFF none)
};

} // namespace

// 0x49C740
void SmfWriter::writeBE32(uint32_t value)
{
    const uint8_t b[4] = {uint8_t(value >> 24), uint8_t(value >> 16), uint8_t(value >> 8), uint8_t(value)};
    if (!outFile || !outFile->write(reinterpret_cast<const char*>(b), 4))
        throw MidiWriteError{};
}

// 0x49C7A0
void SmfWriter::writeVarLen(uint32_t value, int32_t& byteCounter)
{
    uint8_t buf[5];
    uint8_t* p = buf + 5;
    do {
        *--p = uint8_t(value | 0x80);
        value >>= 7;
    } while (value);
    buf[4] &= 0x7F;
    const int32_t len = int32_t(buf + 5 - p);
    byteCounter += len;
    if (!outFile || !outFile->write(reinterpret_cast<const char*>(p), len))
        throw MidiWriteError{};
}

// 0x49C800
void SmfWriter::writeEvent(const uint8_t* data, uint16_t len)
{
    writeVarLen(uint32_t(curTick - lastEventTick), trackBytes);
    trackBytes += len;
    lastEventTick = curTick;
    if (!outFile || !outFile->write(reinterpret_cast<const char*>(data), len))
        throw MidiWriteError{};
}

// 0x49C870
void SmfWriter::writeTempo(unsigned bpm)
{
    const unsigned us = 60000000u / bpm;
    const uint8_t ev[6] = {0xFF, 0x51, 0x03, uint8_t(us >> 16), uint8_t(uint16_t(us) >> 8), uint8_t(us)};
    writeEvent(ev, 6);
}

// 0x49C910. One MTrk: walks sections -> playing sequences -> entries (any
// entry value is taken as a block number) -> lines. Per line and track:
// the instrument column loads volume / hold; commands of all pages at the
// line start (08 hold, 09 ticks per line, 0C volume (hex when SubSong
// flags bit 0, else decimal), 0F tempo / 0F00 skip the rest of the block /
// 0FFF note off); a note turns the previous one off, sends a program
// change when the preset differs, and its note-on at tick 0. Then every
// tick: hold countdown (page 0), pitch bend 01 / 02 / 03 / 13, CC 00 / 04 /
// 0E / 17 (the 05 command sets 00's controller), sustain 0FFA / 0FFB,
// aftertouch 0A / 0D, SysEx dumps 10. MED bugs kept: see the notes in the
// code. Throws MidiWriteError.
void SmfWriter::saveSubSong(const std::string& path, Song& song, SubSong& ss)
{
    // Per MIDI channel (-1..30, see below): last program, pitch bend, the
    // controller cmd 00 sends.
    std::array<int16_t, 33> program{};
    std::array<uint16_t, 33> pitch{};
    std::array<uint8_t, 33> ccNumber{};
    auto chIdx = [](int ch) { return size_t(ch + 1) < 33 ? size_t(ch + 1) : 0; };
    const int16_t songVolume = int16_t(ss.songVolume);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open())
        return;
    outFile = &file;
    struct Reset {
        ~Reset() { SmfWriter::outFile = nullptr; }
    } reset;

    const uint16_t lpb = ss.tempo.linesPerBeat;
    const uint16_t tempo = ss.tempo.tempo;
    uint16_t ticks = ss.tempo.ticksPerLine;
    const int division = int(ticks) * int(lpb);
    g_mthd[12] = uint8_t(division >> 8);
    g_mthd[13] = uint8_t(division);
    if (!file.write(reinterpret_cast<const char*>(g_mthd), 14))
        throw MidiWriteError{};
    if (!file.write(reinterpret_cast<const char*>(kMtrk), 8))
        throw MidiWriteError{};
    curTick = 0;
    trackBytes = 0;
    lastEventTick = 0;
    g_timeSignature[5] = uint8_t(lpb * ticks);
    g_timeSignature[3] = 4;
    g_timeSignature[4] = 2;
    g_keySignature[3] = 0;
    writeEvent(g_timeSignature, 7);
    writeEvent(g_keySignature, 5);
    writeTempo(tempo);

    int maxTracks = -1;
    for (const auto& b : ss.blocks)
        maxTracks = std::max(maxTracks, b->numTracks);
    std::vector<TrackState> state(size_t(std::max(maxTracks, 0)));
    // MED's calloc'd records start all zero (pending included).
    for (TrackState& st : state)
        st.pending[0] = 0;

    auto blockAt = [&](uint32_t idx) -> Block* { return idx < ss.blocks.size() ? ss.blocks[idx].get() : nullptr; };

    for (size_t sec = 0; sec < ss.sections.size(); ++sec) {
        const uint32_t psIdx = uint32_t(ss.sections[sec]);
        PlaySeq* ps = psIdx < ss.playSeqs.size() ? ss.playSeqs[psIdx].get() : nullptr;
        if (!ps)
            continue;
        for (size_t pos = 0; pos < ps->entries.size(); ++pos) {
            const uint32_t blockIdx = uint32_t(ps->entries[pos]->value);
            Block* blk = blockAt(blockIdx);
            if (!blk)
                continue;
            for (int k = 0; k < blk->numLines; ++k) {
                bool skipBlock = false;
                for (int m = 0; m < blk->numTracks; ++m) {
                    const uint8_t trackVol = ss.trackVolume[size_t(m)];
                    TrackState& st = state[size_t(m)];
                    st.pending[0] = 0xFF;
                    const NoteCell& cell = blk->note(k, m);
                    Instrument* ins;
                    if (cell.instr && unsigned(cell.instr - 1) < 0x3F && (ins = song.instrument(cell.instr - 1u))) {
                        st.instr = uint8_t(cell.instr - 1);
                        st.volume = ins->volume;
                        st.hold = ins->hold;
                        st.transpose = uint16_t(ins->transpose);
                    } else {
                        ins = song.instrument(st.instr);
                    }
                    for (int pg = 0; pg < blk->numCmdPages; ++pg) {
                        const CmdCell& c = blk->cmd(pg, k, m);
                        const uint8_t a = c.arg1;
                        switch (c.cmd) {
                        case 0x08:
                            st.hold = a & 0xF;
                            break;
                        case 0x09:
                            ticks = a;
                            break;
                        case 0x0C:
                            if (ss.flags & 1)
                                st.volume = a;
                            else
                                st.volume = (a & 0xF) + 10 * (a >> 4);
                            break;
                        case 0x0F:
                            if (!a) {
                                skipBlock = true;
                            } else if (a < 0xF0) {
                                const unsigned us = 0x3938700u / a;
                                const uint8_t ev[6] = {0xFF, 0x51, 0x03, uint8_t(us >> 16), uint8_t(us >> 8), uint8_t(us)};
                                writeEvent(ev, 6);
                            } else if (a == 0xFF && st.sounding) {
                                if (st.sounding <= 0x7F) {
                                    const uint8_t ev[3] = {uint8_t(st.channel | 0x90), st.sounding, 0};
                                    writeEvent(ev, 3);
                                }
                                st.sounding = 0;
                            }
                            break;
                        default:
                            break;
                        }
                    }
                    const uint8_t noteIn = cell.note;
                    if (!noteIn)
                        continue;
                    uint8_t note = noteIn;
                    st.note = noteIn;
                    st.holdCount = st.hold;
                    if (!st.hold)
                        st.holdCount = 255;
                    if (st.sounding) {
                        const uint8_t old = st.sounding;
                        st.sounding = 0;
                        if (old <= 0x7F) {
                            const uint8_t ev[3] = {uint8_t(st.channel | 0x90), old, 0};
                            writeEvent(ev, 3);
                        }
                    }
                    if (!ins)
                        continue;  // MED dereferenced a null instrument here
                    const int32_t midiCh = ins->midiChannel;
                    if (!uint16_t(midiCh))
                        continue;
                    int32_t vel = int32_t((uint32_t(int32_t(songVolume) * int32_t(trackVol)) * uint32_t(st.volume)) >> 12);
                    note = uint8_t(note + ins->transpose + ss.playTranspose - 1);
                    if (vel > 127)
                        vel = 127;
                    int32_t chBits = midiCh;
                    if ((midiCh & 0x80) == 0)
                        st.sounding = note;
                    else
                        chBits = midiCh & 0x7F;
                    // Channel 0 or > 16 gives -1 / 16..30: MED indexed its
                    // per-channel arrays with that (and overran them).
                    const int16_t ch = int16_t(uint16_t((chBits & 0x1F) - 1));
                    st.channel = uint8_t(ch);
                    const int32_t preset = ins->midiProgram;
                    if (uint16_t(preset) && int16_t(preset) != program[chIdx(ch)]) {
                        program[chIdx(ch)] = int16_t(preset);
                        const uint8_t ev[2] = {uint8_t(ch | 0xC0), uint8_t(preset - 1)};
                        writeEvent(ev, 2);
                    }
                    if (!vel) {
                        st.sounding = 0xFF;
                        continue;
                    }
                    st.pending[0] = uint8_t(ch | 0x90);
                    st.pending[1] = note;
                    st.pending[2] = uint8_t(vel);
                }

                // Hold look-ahead. MED's choice of cells, kept: the note
                // cell is the *current* line's (index k into the next line's
                // block), the command is the next line's; and past the end
                // of the playing sequence it took the current section's
                // first entry instead of the next section's.
                bool scan = true;
                uint32_t nextBlock = blockIdx;
                int nextLine = k + 1;
                if (k + 1 >= blk->numLines) {
                    nextLine = 0;
                    if (pos + 1 < ps->entries.size()) {
                        nextBlock = uint32_t(ps->entries[pos + 1]->value);
                    } else if (sec + 1 < ss.sections.size()) {
                        const uint32_t idx = uint32_t(ss.sections[sec]);
                        PlaySeq* cur = idx < ss.playSeqs.size() ? ss.playSeqs[idx].get() : nullptr;
                        if (cur && !cur->entries.empty())
                            nextBlock = uint32_t(cur->entries[0]->value);
                        else
                            scan = false;  // MED dereferenced null here
                    } else {
                        scan = false;
                    }
                }
                if (scan) {
                    Block* nb = blockAt(nextBlock);
                    for (int t = 0; nb && t < blk->numTracks; ++t) {
                        TrackState& st = state[size_t(t)];
                        if (st.holdCount < 0)
                            continue;
                        const size_t ni = size_t(t + k * nb->numTracks);
                        const NoteCell nc = ni < nb->notes.size() ? nb->notes[ni] : NoteCell{};
                        if (!nc.note) {
                            if (!nc.instr)
                                continue;
                            st.holdCount += ticks;
                        } else {
                            const size_t ci = size_t(t + nextLine * nb->numTracks);
                            if (ci < nb->cmdPages[0].size() && nb->cmdPages[0][ci].cmd == 3)
                                st.holdCount += ticks;
                        }
                    }
                }

                for (int tick = 0; tick < ticks; ++tick) {
                    for (int pg = 0; pg < blk->numCmdPages; ++pg) {
                        for (int t = 0; t < blk->numTracks; ++t) {
                            TrackState& st = state[size_t(t)];
                            const CmdCell& c = blk->cmd(pg, k, t);
                            const uint8_t a = c.arg1;
                            if (pg == 0 && st.holdCount >= 0) {
                                const int32_t hc = st.holdCount;
                                st.holdCount = hc - 1;
                                if (hc - 1 < 0 && st.sounding) {
                                    if (st.sounding <= 0x7F) {
                                        const uint8_t ev[3] = {uint8_t(st.channel | 0x90), st.sounding, 0};
                                        writeEvent(ev, 3);
                                    }
                                    st.sounding = 0;
                                }
                            }
                            const uint8_t ch = st.channel;
                            const size_t ci = chIdx(int8_t(ch));
                            uint8_t ev[3] = {ch, 0, 0};
                            auto controller = [&](uint8_t number, uint8_t value) {
                                ev[0] = uint8_t(ch | 0xB0);
                                ev[1] = number;
                                ev[2] = value;
                                writeEvent(ev, 3);
                            };
                            auto bend = [&](uint32_t v) {
                                pitch[ci] = uint16_t(v);
                                ev[0] = uint8_t(ch | 0xE0);
                                ev[1] = uint8_t(v & 0x7F);
                                ev[2] = uint8_t((v >> 7) & 0x7F);
                                writeEvent(ev, 3);
                            };
                            switch (int8_t(c.cmd)) {
                            case 0x00:
                                if (a && !tick)
                                    controller(ccNumber[ci], a);
                                break;
                            case 0x01:
                                if (a) {
                                    uint32_t v = uint16_t(pitch[ci] + 8 * a);
                                    if (v > 0x3FFF)
                                        v = 0x3FFF;
                                    bend(v);
                                } else if (!tick) {
                                    bend(0x2000);
                                }
                                break;
                            case 0x02:
                                if (a) {
                                    // Compared with a, not 8 * a: it wraps below 0.
                                    const uint16_t cur = pitch[ci];
                                    bend(cur > a ? 65528u * a + cur : 0u);
                                } else if (!tick) {
                                    bend(0x2000);
                                }
                                break;
                            case 0x03:
                            case 0x13:
                                if (!tick)
                                    bend(uint16_t((a + 128) << 6));
                                break;
                            case 0x04:
                                if (!tick)
                                    controller(1, a);
                                break;
                            case 0x05:
                                if (!tick && a)
                                    ccNumber[ci] = a;
                                break;
                            case 0x0A:
                                if (!tick) {
                                    ev[0] = uint8_t(ch | 0xA0);
                                    ev[1] = st.sounding;
                                    ev[2] = a;
                                    writeEvent(ev, 3);
                                }
                                break;
                            case 0x0D:
                                if (!tick) {
                                    ev[0] = uint8_t(ch | 0xD0);
                                    ev[1] = a;
                                    writeEvent(ev, 2);
                                }
                                break;
                            case 0x0E:
                                if (!tick)
                                    controller(10, a);
                                break;
                            case 0x0F:
                                if (!tick) {
                                    if (a == 250)
                                        controller(64, 127);
                                    else if (a == 251)
                                        controller(64, 0);
                                }
                                break;
                            case 0x10: {
                                // A MIDI dump, sent on every tick of the line.
                                // Only the delta and the status byte are
                                // counted in the MTrk length (MED).
                                if (a >= ss.midiDumps.size())
                                    break;  // MED dereferenced null here
                                const MidiDump& dump = *ss.midiDumps[a];
                                const uint8_t* p = dump.data.data();
                                uint32_t left = uint32_t(dump.data.size());
                                uint8_t status;
                                if (left > 1 && p[0] == 0xF0) {
                                    --left;
                                    ++p;
                                    status = 0xF0;
                                } else {
                                    status = 0xF7;
                                }
                                while (left) {
                                    writeVarLen(uint32_t(curTick - lastEventTick), trackBytes);
                                    ++trackBytes;
                                    lastEventTick = curTick;
                                    if (!outFile->write(reinterpret_cast<const char*>(&status), 1))
                                        throw MidiWriteError{};
                                    status = 0xF7;
                                    const uint8_t chunk = uint8_t(left <= 0x7F ? left : 127);
                                    if (!outFile->write(reinterpret_cast<const char*>(&chunk), 1))
                                        throw MidiWriteError{};
                                    if (!outFile->write(reinterpret_cast<const char*>(p), chunk))
                                        throw MidiWriteError{};
                                    p += chunk;
                                    left -= chunk;
                                }
                                break;
                            }
                            case 0x17:
                                if (!tick)
                                    controller(7, a);
                                break;
                            default:
                                break;
                            }
                        }
                    }
                    if (!tick) {
                        for (int t = 0; t < blk->numTracks; ++t) {
                            TrackState& st = state[size_t(t)];
                            if (st.pending[0] != 0xFF)
                                writeEvent(st.pending, 3);
                        }
                    }
                    ++curTick;
                }
                if (skipBlock)
                    break;
            }
        }
    }

    writeEvent(kEndOfTrack, 3);
    if (!file.seekp(18))
        throw MidiWriteError{};
    writeBE32(uint32_t(trackBytes));
    file.close();
}

} // namespace med
