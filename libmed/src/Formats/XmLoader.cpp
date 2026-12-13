#include "Formats/XmLoader.h"

#include "Formats/FormatUtil.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/Song.h"

#include <cstring>
#include <memory>

namespace med {

// 0x485480. Called after SongLoader read "Extended module: " (17 bytes).
// Notes 1..12 stay, 13..83 drop an octave, 84..96 are lost, 97 is the
// note-off (0x80). The volume column goes to command page 0, the effect
// to page 1.
void XmLoader::load(Song& song, MFile& f)
{
    ScopedStatus status(loadStr(304));
    song.appendSubSong(true);
    SubSong* ss = song.curSubSong;

    char name[21];
    f.read(name, 20);
    name[20] = 0;
    for (int i = 19; i >= 0 && name[i] == ' '; --i)
        name[i] = 0;
    debugTrace("Loading XM called %s\n", name);
    ss->setName(name);
    char skip[21];
    f.read(skip, 21);
    if (uint16_t(f.readLE16()) < 0x104)
        throw OM_Error_File(loadStr(245), {});
    const int32_t hdrPos = f.tell();
    const int32_t patternStart = int32_t(f.readLE32()) + hdrPos;
    debugTrace("pattstart = %d\n", patternStart);
    const int songLen = uint16_t(f.readLE16());
    debugTrace("songlen = %d\n", songLen);
    f.readLE16();
    const int numChans = uint16_t(f.readLE16());
    debugTrace("numchans = %d\n", numChans);
    ss->setNumTracks(unsigned(numChans));
    const int numPatterns = uint16_t(f.readLE16());
    debugTrace("numpatt = %d\n", numPatterns);
    int numInstr = uint16_t(f.readLE16());
    debugTrace("numinstr = %d\n", numInstr);
    if (numInstr > 63)
        numInstr = 63;
    f.readLE16();
    ss->setBpmMode(1);
    ss->setLinesPerBeat(4);
    ss->setTicksPerLine(uint16_t(f.readLE16()));
    ss->setTempo(uint16_t(f.readLE16()));
    ss->appendSection(0);
    auto psOwned = std::make_unique<PlaySeq>();
    PlaySeq* ps = psOwned.get();
    ss->appendPlaySeq(std::move(psOwned));
    std::memset(effectMemory, 0, sizeof effectMemory);
    for (int i = 0; i < songLen; ++i) {
        auto e = std::make_unique<PlaySeqEntry>();
        e->value = f.readU8();
        e->type = 0;
        ps->entries.push_back(std::move(e));
    }

    f.seek(patternStart);
    for (int p = 0; p < numPatterns; ++p) {
        // Per channel + 32 * effect: last nonzero parameter of effects
        // 1..7 and 10 (0 = use it).
        uint8_t memory[1024];
        std::memset(memory, 0, sizeof memory);
        const int32_t pos = f.tell();
        const int32_t dataStart = int32_t(f.readLE32()) + pos;
        f.readU8();
        const int rows = uint16_t(f.readLE16());
        const uint16_t packedSize = uint16_t(f.readLE16());
        auto blkOwned = std::make_unique<Block>(rows, ss->numTracks, 2);
        Block* blk = blkOwned.get();
        ss->appendBlock(std::move(blkOwned));
        f.seek(dataStart);
        for (int row = 0; row < rows; ++row) {
            for (int ch = 0; ch < ss->numTracks; ++ch) {
                uint8_t note = 0, instr = 0, vol = 0, eff = 0, param = 0;
                const uint8_t first = f.readU8();
                bool readParam = true;
                if ((first & 0x80) == 0) {
                    note = first;
                    instr = f.readU8();
                    vol = f.readU8();
                    eff = f.readU8();
                } else {
                    if (first & 1)
                        note = f.readU8();
                    if (first & 2)
                        instr = f.readU8();
                    if (first & 4)
                        vol = f.readU8();
                    if (first & 8)
                        eff = f.readU8();
                    readParam = (first & 0x10) != 0;
                }
                if (readParam)
                    param = f.readU8();

                NoteCell& nc = blk->note(row, ch);
                if (note && note <= 12)
                    nc.note = note;
                else if (note > 12 && note < 0x54)
                    nc.note = uint8_t(note - 12);
                else if (note == 97)
                    nc.note = 0x80;
                if (instr < 0x3F) {
                    nc.instr = instr;
                    if (!effectMemory[instr])
                        effectMemory[instr] = 1;
                }

                CmdCell& vc = blk->cmd(0, row, ch);
                if (vol == 0x10) {
                    vc.cmd = 0x0C;
                    vc.arg1 = 0;
                    vc.arg2 = 0;
                } else if (vol > 0x10 && vol <= 0x5F) {
                    // Volume: arg2 is left as it was.
                    vc.cmd = 0x0C;
                    vc.arg1 = uint8_t(2 * (vol - 16) - 1);
                } else {
                    bool set = true;
                    uint8_t arg = 0;
                    if (vol >= 0x60 && vol <= 0x6F) {
                        vc.cmd = 0x0D;            // volume slide down
                        arg = uint8_t(vol - 96);
                    } else if (vol >= 0x70 && vol <= 0x7F) {
                        vc.cmd = 0x0D;            // volume slide up
                        arg = uint8_t(vol << 4);
                    } else if (vol >= 0x80 && vol <= 0x8F) {
                        vc.cmd = 0x1A;            // fine volume down
                        arg = uint8_t(vol + 0x80);
                    } else if (vol >= 0x90 && vol <= 0x9F) {
                        vc.cmd = 0x1B;            // fine volume up
                        arg = uint8_t(vol + 112);
                    } else if (vol >= 0xA0 && vol <= 0xAF) {
                        vc.cmd = 0x14;            // vibrato speed
                        arg = uint8_t(vol << 4);
                    } else if (vol >= 0xB0 && vol <= 0xBF) {
                        vc.cmd = 0x14;            // vibrato depth
                        arg = uint8_t(vol + 80);
                    } else if (vol >= 0xF0) {
                        vc.cmd = 0x03;            // tone portamento
                        arg = uint8_t(vol + 16);
                    } else {
                        set = false;              // 0..0x0F, 0xC0..0xEF: nothing
                    }
                    if (set) {
                        vc.arg1 = arg;
                        vc.arg2 = 0;
                    }
                }

                CmdCell& c = blk->cmd(1, row, ch);
                switch (eff) {
                case 0: case 1: case 2: case 3: case 5: case 6: case 7: case 0xB: case 0xC:
                    c.cmd = eff;
                    break;
                case 4:
                case 8:
                    // MED's switch set 0x14 for vibrato and fell through to
                    // the panning case (0x2E): a missing break, kept.
                    c.cmd = 0x2E;
                    break;
                case 9: c.cmd = 0x19; break;
                case 0xA: c.cmd = 0x0D; break;
                case 0x1B: c.cmd = 0x1F; break;
                default: break;
                }
                switch (eff) {
                case 0:
                    c.arg2 = param;
                    c.cmd = 0;
                    c.arg1 = 0;
                    break;
                case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 10: {
                    uint8_t& mem = memory[ch + 32 * eff];
                    if (param) {
                        mem = param;
                        c.arg1 = param;
                    } else {
                        c.arg1 = mem;
                    }
                    break;
                }
                case 8:
                    c.arg1 = uint8_t(int8_t(param) / 16);
                    break;
                case 9:
                    c.arg2 = param;
                    c.arg1 = 0;
                    break;
                case 13:
                    c.arg1 = 0;
                    c.arg2 = 0;
                    c.cmd = param ? 0x0F : 0x1D;
                    break;
                case 14:
                    switch (param >> 4) {
                    case 1: case 2: case 6: case 0xA: case 0xB: case 0xE:
                        c.cmd = uint8_t((param >> 4) | 0x10);
                        c.arg1 = param & 0xF;
                        c.arg2 = 0;
                        break;
                    case 5:
                        c.cmd = 0x15;
                        c.arg1 = uint8_t(((param & 0xF) > 7 ? 0xF0 : 0) | (param & 0xF));
                        c.arg2 = 0;
                        break;
                    case 9:
                        c.cmd = (param & 0xF) ? 0x1F : 0;
                        c.arg1 = param & 0xF;
                        c.arg2 = 0;
                        break;
                    case 0xC:
                        c.cmd = 0x18;
                        c.arg1 = param & 0xF;
                        c.arg2 = 0;
                        break;
                    case 0xD:
                        c.cmd = (param & 0xF) ? 0x1F : 0;
                        c.arg1 = uint8_t(param << 4);
                        c.arg2 = 0;
                        break;
                    default:
                        c.cmd = 0;
                        c.arg1 = 0;
                        c.arg2 = 0;
                        break;
                    }
                    break;
                case 15:
                    c.arg1 = param;
                    c.arg2 = 0;
                    c.cmd = param <= 0x20 ? 0x09 : 0x0F;
                    break;
                case 27:
                    c.cmd = 0x1F;
                    c.arg1 = param & 0xF;
                    c.arg2 = 0;
                    break;
                default:
                    // B (jump) and C (volume) included: cleared.
                    c.arg2 = 0;
                    c.cmd = 0;
                    c.arg1 = 0;
                    break;
                }
            }
        }
        f.seek(dataStart + packedSize);
    }

    for (int i = 0; i < numInstr; ++i) {
        const int32_t pos = f.tell();
        debugTrace("Reading instrument at %d\n", pos);
        const int32_t hdrEnd = int32_t(f.readLE32()) + pos;
        Instrument* ins = song.instrument(unsigned(i));
        char iname[23];
        f.read(iname, 22);
        iname[22] = 0;
        ins->setName(iname);
        f.readU8();
        const uint16_t numSamples = uint16_t(f.readLE16());
        if (!numSamples) {
            f.seek(hdrEnd);
            continue;
        }
        debugTrace("Reading extended instrument header at %d\n", f.tell());
        const uint32_t sampleHdrSize = f.readLE32();
        f.seek(hdrEnd);
        // Only the first sample is loaded; the others' data is skipped.
        int32_t otherBytes = 0;
        uint32_t frames = 0;
        uint32_t loopStart = 0;
        uint32_t loopLen = 0;
        uint8_t type = 0;
        bool is16 = false;
        for (uint16_t k = 0; k < numSamples; ++k) {
            const int32_t len = int32_t(f.readLE32());
            if (k) {
                otherBytes += len;
                debugTrace("Sample byte length = %d\n", len);
                f.skip(int32_t(sampleHdrSize - 4));
            } else {
                frames = uint32_t(len);
                debugTrace("Sample byte length = %d\n", len);
                loopStart = f.readLE32();
                loopLen = f.readLE32();
                const uint8_t vol = f.readU8();
                if (vol)
                    ins->setVolume(unsigned(2 * vol - 1));
                ins->setFineTune(int16_t(f.readS8() / 16));
                type = f.readU8();
                f.readU8();
                ins->setTranspose(int16_t(f.readS8()));
                f.readU8();
                f.skip(int32_t(sampleHdrSize - 18));
                is16 = (type & 0x10) != 0;
                if (is16)
                    frames >>= 1;
            }
        }
        if (frames) {
            debugTrace("Loading sample data at %d\n", f.tell());
            auto smp = std::make_unique<Sample>();
            smp->is16Bit = is16;
            SampleData& d = smp->detach();
            d.setNumChannels(1);
            d.resize(int32_t(frames), true);
            if (is16) {
                int16_t acc = 0;
                for (uint32_t n = 0; n < frames; ++n) {
                    acc = int16_t(acc + f.readLE16());
                    smp->detach().left[n] = fmt::sampleValue(acc, smp->is16Bit);
                }
            } else {
                int8_t acc = 0;
                for (uint32_t n = 0; n < frames; ++n) {
                    acc = int8_t(acc + f.readS8());
                    smp->detach().left[n] = fmt::sampleValue(acc << 8, smp->is16Bit);
                }
            }
            song.setInstrumentSample(i, std::move(smp));
            if (is16) {
                loopStart >>= 1;
                loopLen >>= 1;
            }
            song.setSampleLoop(unsigned(i), int(loopStart), int(loopLen), (type & 3) != 0);
            song.sample(i)->setPingPong((type & 3) == 2);
        }
        if (otherBytes) {
            debugTrace("Skipping %d bytes of unread sample data\n", otherBytes);
            f.skip(otherBytes);
        }
    }
}

} // namespace med
