#include "Formats/ModLoader.h"

#include "Formats/FormatUtil.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/Song.h"

#include <cstring>
#include <memory>
#include <vector>

namespace med {

// g_modPeriodTable 0xD54AB0 (37 entries read: the 0 ends the search).
const uint16_t ModLoader::periodTable[] = {
    856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
    428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
    214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113,
    0,
};

// 0x482B40
void ModLoader::convertPattern(const uint8_t* modPattern, Block& blk)
{
    const uint8_t* p = modPattern;
    for (int line = 0; line < 64; ++line) {
        for (int track = 0; track < blk.numTracks; ++track) {
            const uint16_t word = uint16_t((p[0] << 8) | p[1]);
            // Instrument: low nibble of byte 2, +16 when bit 12 or 15 of the
            // first word is set (MED's test is & 0x9000).
            const uint8_t instr = uint8_t((p[2] >> 4) + ((word & 0x9000) ? 0x10 : 0));
            const uint16_t period = word & 0xFFF;
            uint8_t note = 0;
            if (period) {
                unsigned idx;
                do
                    idx = note++;
                while (period < periodTable[idx] && note < 0x25);
                if (note == 37)
                    note = 0;
                else if (note)
                    note = uint8_t(note + 24);
            }
            NoteCell& nc = blk.note(line, track);
            nc.note = note;
            nc.instr = instr;

            uint8_t arg1 = p[3];
            uint8_t cmd = p[2] & 0xF;
            uint8_t arg2 = 0;
            p += 4;
            switch (cmd) {
            case 4:
                cmd = 0x14;
                break;
            case 0xD:
                if (!arg1) {
                    cmd = 0x0F;
                    arg1 = 0;
                    break;
                }
                cmd = 0x1D;
                arg1 = uint8_t(10 * (arg1 >> 4) + (arg1 & 0xF));
                break;
            case 0xA:
                cmd = 0x0D;
                break;
            case 0xE:
                switch (arg1 & 0xF0) {
                case 0x10:
                case 0x20:
                case 0x60:
                case 0xA0:
                case 0xB0:
                case 0xE0:
                    cmd = uint8_t((arg1 >> 4) | 0x10);
                    arg1 &= 0xF;
                    break;
                case 0x50:
                    cmd = 0x15;
                    arg1 = uint8_t(((arg1 & 0xF) > 7 ? 0xF0 : 0) | (arg1 & 0xF));
                    break;
                case 0x90:
                    arg1 &= 0xF;
                    cmd = arg1 ? 0x1F : 0;
                    break;
                case 0xC0:
                    cmd = 0x18;
                    arg1 &= 0xF;
                    break;
                case 0xD0:
                    cmd = (arg1 & 0xF) ? 0x1F : 0;
                    arg1 = uint8_t(arg1 << 4);
                    break;
                default:
                    cmd = 0;
                    arg1 = 0;
                    break;
                }
                break;
            case 0xF:
                cmd = arg1 > 0x20 ? 0x0F : 0x09;
                break;
            case 9:
                cmd = 0x19;
                arg2 = arg1;
                arg1 = 0;
                break;
            case 0xC:
                arg1 = arg1 ? uint8_t(2 * arg1 - 1) : 0;
                break;
            default:
                // Arpeggio: the parameter goes to the second argument.
                if (!cmd && arg1) {
                    arg2 = arg1;
                    arg1 = 0;
                }
                break;
            }
            CmdCell& c = blk.cmd(0, line, track);
            c.cmd = cmd;
            c.arg1 = arg1;
            c.arg2 = arg2;
        }
    }
}

// 0x483EF0. The status message is string 302. The file is read from the
// start: 20-byte title, 31 sample headers, song length, restart byte, 128
// orders, the format tag; the patterns (as many as the highest order + 1,
// as long as pattern data remains: the sample data is subtracted from what
// follows), then the samples. MED's UpdateWindow calls are gone.
void ModLoader::load(Song& song, MFile& f, int numChannels)
{
    ScopedStatus status(loadStr(302));
    f.seek(0);
    const int32_t patternBytes = numChannels << 8;
    const int32_t fileSize = f.getSize();

    // MED's stack layout: title, then the sample headers right after it;
    // an unterminated 20-character title runs into the first sample name
    // (SubSong::setName read up to the first NUL).
    uint8_t header[20 + 31 * sizeof(MODsampleHeader)] = {};
    f.read(header, 20);
    auto* samplesHdr = reinterpret_cast<MODsampleHeader*>(header + 20);
    for (int i = 0; i < 31; ++i) {
        f.read(samplesHdr[i].name, 22);
        f.readStruct(&samplesHdr[i].lengthWords, "WBBWW");
    }
    const uint8_t songLength = f.readU8();
    f.readU8();
    uint8_t orders[128];
    f.read(orders, 128);
    f.readBE32();

    int32_t sampleBytes = 0;
    for (int i = 0; i < 31; ++i)
        sampleBytes += 2 * samplesHdr[i].lengthWords;
    int32_t patternData = fileSize - f.tell() - sampleBytes;
    if (patternData < 0)
        throw OM_Error_File(loadStr(240), {});

    int maxOrder = 0;
    for (int i = 0; i < 128; ++i)
        if (orders[i] > maxOrder)
            maxOrder = orders[i];
    int patterns = maxOrder + 1;

    song.appendSubSong(true);
    SubSong* ss = song.curSubSong;
    ss->setName(fmt::fixedString(reinterpret_cast<const char*>(header), sizeof header));

    std::vector<uint8_t> buf(size_t(patternBytes), 0);
    while (patterns) {
        --patterns;
        if (patternData <= 0)
            break;
        auto blk = std::make_unique<Block>(64, numChannels, 1);
        Block* b = blk.get();
        ss->appendBlock(std::move(blk));
        int32_t n;
        if (patternData < patternBytes) {
            n = patternData;
            std::fill(buf.begin(), buf.end(), uint8_t(0));
        } else {
            n = patternBytes;
        }
        f.read(buf.data(), n);
        patternData -= n;
        convertPattern(buf.data(), *b);
    }

    ss->appendSection(0);
    auto ps = std::make_unique<PlaySeq>();
    PlaySeq* seq = ps.get();
    ss->appendPlaySeq(std::move(ps));
    for (int i = 0; i < songLength; ++i) {
        auto e = std::make_unique<PlaySeqEntry>();
        e->value = orders[i];
        e->type = 0;
        seq->entries.push_back(std::move(e));
    }

    ss->flags |= 2;
    ss->setBpmMode(1);
    ss->setLinesPerBeat(4);
    ss->setTicksPerLine(6);
    ss->setTempo(125);
    ss->setNumTracks(unsigned(int16_t(numChannels)));
    ss->flags |= 4;
    // Amiga panning L R R L for the first 32 tracks.
    for (int t = 0; t < 32; t += 4) {
        ss->setTrackPan(t, -16);
        ss->setTrackPan(t + 1, 16);
        ss->setTrackPan(t + 2, 16);
        ss->setTrackPan(t + 3, -16);
    }

    for (unsigned i = 0; i < 31; ++i) {
        const MODsampleHeader& sh = samplesHdr[i];
        Instrument* ins = song.instrument(i);
        ins->setName(fmt::fixedString(sh.name, 22));
        ins->setVolume(sh.volume ? unsigned(2 * sh.volume - 1) : 0);
        ins->flags &= 0xFFFFFFE9;
        int8_t ft = int8_t(sh.finetune & 0xF);
        if (ft & 8)
            ft = int8_t(ft | 0xF0);
        ins->setFineTune(ft);
    }

    for (unsigned i = 0; i < 31; ++i) {
        const MODsampleHeader& sh = samplesHdr[i];
        const int32_t length = 2 * sh.lengthWords;
        if (!length)
            continue;
        auto smp = std::make_unique<Sample>();
        SampleData& d = smp->detach();
        d.setNumChannels(1);
        d.resize(length, true);
        d.setRange(2 * sh.repeatStartWords, 2 * (sh.repeatStartWords + sh.repeatLenWords));
        d.setLoopOn(sh.repeatLenWords > 1);
        for (int32_t j = 0; j < length; ++j) {
            const int8_t b = f.readS8();
            smp->detach().left[size_t(j)] = fmt::sampleValue(b << 8, smp->is16Bit);
        }
        song.setInstrumentSample(int(i), std::move(smp));
    }
}

} // namespace med
