#include "Formats/S3mLoader.h"

#include "Formats/FormatUtil.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/Mixer.h"
#include "med/Song.h"

#include <cstring>
#include <memory>
#include <vector>

namespace med {

namespace {

// The S3M instrument header, 0x50 bytes (little-endian).
#pragma pack(push, 1)
struct S3mInstrument {
    uint8_t type;            // +0  1 = sample
    char fileName[12];       // +1
    uint8_t memSeg[3];       // +13 parapointer: [0] high byte, [1..2] low word
    uint32_t length;         // +16
    uint16_t loopBeginLo;    // +20
    uint16_t loopBeginHi;    // +22
    uint16_t loopEndLo;      // +24
    uint16_t loopEndHi;      // +26
    uint8_t volume;          // +28
    uint8_t reserved29;      // +29
    uint8_t pack;            // +30
    uint8_t flags;           // +31 1 loop, 2 stereo, 4 16-bit
    uint16_t c2spd;          // +32 (low word)
    uint8_t reserved34[14];  // +34
    char name[28];           // +48
    char scrs[4];            // +76
};
#pragma pack(pop)
static_assert(sizeof(S3mInstrument) == 0x50);

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

} // namespace

// 0x4845F0. Called with the file positioned anywhere (seeks to 0).
void S3mLoader::load(Song& song, MFile& f)
{
    ScopedStatus status(loadStr(303));
    f.seek(0);
    song.appendSubSong(true);
    SubSong* ss = song.curSubSong;

    S3Mheader hdr{};
    {
        uint8_t raw[0x60];
        f.read(raw, 0x60);
        std::memcpy(&hdr, raw, 0x60);
        // The header is little-endian on disk; the struct is read raw.
        hdr.ordNum = le16(raw + 32);
        hdr.insNum = le16(raw + 34);
        hdr.patNum = le16(raw + 36);
        hdr.flags = le16(raw + 38);
        hdr.trackerVersion = le16(raw + 40);
        hdr.fileFormat = le16(raw + 42);
    }
    char title[29];
    std::memcpy(title, hdr.title, 28);
    title[28] = 0;
    fmt::oemToAnsi(title, 28);
    ss->setName(title);
    if ((hdr.flags & 0x40) == 0 && hdr.trackerVersion != 0x1300)
        ss->flags |= 2;
    ss->setBpmMode(1);
    ss->setLinesPerBeat(4);
    ss->setTicksPerLine(hdr.initialSpeed);
    ss->setTempo(hdr.initialTempo);
    ss->setSongVolume(hdr.globalVol);
    ss->appendSection(0);
    auto psOwned = std::make_unique<PlaySeq>();
    PlaySeq* ps = psOwned.get();
    ss->appendPlaySeq(std::move(psOwned));

    std::vector<uint8_t> orders(hdr.ordNum);
    if (!orders.empty())
        f.read(orders.data(), int32_t(orders.size()));
    // MED scanned for the 0xFF end mark without a bound; the port stops at
    // the end of the order list too.
    for (size_t i = 0; i < orders.size() && orders[i] != 0xFF; ++i) {
        if (orders[i] == 0xFE)
            continue;
        auto e = std::make_unique<PlaySeqEntry>();
        e->value = orders[i];
        e->type = 0;
        ps->entries.push_back(std::move(e));
    }

    const bool stereo = int8_t(hdr.masterVol) < 0;
    if (stereo)
        ss->flags |= 4;
    unsigned lastChannel = 0;
    for (unsigned j = 0; j < 32; ++j) {
        const uint8_t cs = hdr.channelSettings[j];
        if (cs == 0xFF)
            continue;
        lastChannel = j;
        if ((cs & 0x7F) < 8)
            ss->setTrackPan(int(j), -16);
        else if ((cs & 0x7F) < 0x10)
            ss->setTrackPan(int(j), 16);
        if (cs & 0x80)
            ss->setTrackVolume(int(j), 0);
    }
    const unsigned numTracks = lastChannel + 1;
    ss->setNumTracks(unsigned(int16_t(numTracks)));

    std::vector<uint8_t> insPtrRaw(2 * size_t(hdr.insNum));
    std::vector<uint8_t> patPtrRaw(2 * size_t(hdr.patNum));
    if (!insPtrRaw.empty())
        f.read(insPtrRaw.data(), int32_t(insPtrRaw.size()));
    if (!patPtrRaw.empty())
        f.read(patPtrRaw.data(), int32_t(patPtrRaw.size()));

    if (hdr.defaultPan == 0xFC) {
        uint8_t pans[32];
        f.read(pans, 32);
        for (unsigned k = 0; k < 32; ++k) {
            const uint8_t p = pans[k];
            if (p & 0x20) {
                if (p & 0xF)
                    ss->setTrackPan(int(k), int8_t(2 * (p & 0xF) - 14));
                else
                    ss->setTrackPan(int(k), -16);
            } else if (!stereo) {
                ss->setTrackPan(int(k), 0);
            } else {
                ss->setTrackPan(int(k), int8_t(ss->trackPan[k] / 2));
            }
        }
    }

    // Patterns. Effect memory (D, E, F, J, K, L) per channel, cleared for
    // each pattern: index channel + 32 * effect.
    uint8_t memory[1024];
    for (unsigned p = 0; p < hdr.patNum; ++p) {
        unsigned maxChannel = 0;
        std::memset(memory, 0, sizeof memory);
        f.seek(16 * int32_t(le16(&patPtrRaw[2 * p])));
        const uint16_t packedLen = uint16_t(f.readLE16());
        auto blkOwned = std::make_unique<Block>(64, int(numTracks), 2);
        Block* blk = blkOwned.get();
        ss->appendBlock(std::move(blkOwned));
        std::vector<uint8_t> data(packedLen);
        if (packedLen)
            f.read(data.data(), packedLen);
        const uint8_t* ptr = data.data();
        const uint8_t* end = ptr + packedLen;
        int row = 0;
        while (ptr < end) {
            const uint8_t what = *ptr++;
            if (!what) {
                if (++row >= 64)
                    break;
                continue;
            }
            const unsigned ch = what & 0x1F;
            if (what & 0x20) {
                if (ch < numTracks) {
                    const uint8_t n = ptr[0];
                    NoteCell& cell = blk->note(row, int(ch));
                    if (n < 0xFE && (n & 0xF0))
                        cell.note = uint8_t((n & 0xF) + 12 * (n >> 4) - 11);
                    cell.instr = ptr[1];
                }
                ptr += 2;
            }
            if (what & 0x40) {
                if (ch < numTracks) {
                    CmdCell& c = blk->cmd(1, row, int(ch));
                    c.cmd = 0x0C;
                    c.arg1 = *ptr ? uint8_t(2 * *ptr - 1) : 0;
                    c.arg2 = 0;
                }
                ++ptr;
            }
            if (what & 0x80) {
                if (ch < numTracks) {
                    uint8_t cmd = ptr[0];
                    uint8_t arg1 = ptr[1];
                    uint8_t arg2 = 0;
                    if ((cmd >= 4 && cmd <= 6) || cmd == 10 || cmd == 11 || cmd == 12) {
                        uint8_t& mem = memory[ch + 32 * cmd];
                        if (arg1)
                            mem = arg1;
                        else
                            arg1 = mem;
                    }
                    switch (cmd) {
                    case 1: cmd = 0x09; break;    // A speed
                    case 2: cmd = 0x0B; break;    // B jump
                    case 3:                       // C break (decimal)
                        cmd = 0x1D;
                        arg1 = uint8_t(10 * (arg1 >> 4) + (arg1 & 0xF));
                        break;
                    case 4:                       // D volume slide
                        if ((arg1 & 0xF0) == 0xF0) {
                            cmd = 0x1B;
                            arg1 &= 0xF;
                        } else if ((arg1 & 0xF) == 0xF) {
                            cmd = 0x1A;
                            arg1 >>= 4;
                        } else {
                            cmd = 0x0D;
                        }
                        break;
                    case 5:                       // E portamento down
                        if ((arg1 & 0xF0) < 0xE0) {
                            cmd = 0x02;
                        } else {
                            cmd = 0x12;
                            arg1 >>= 4;
                        }
                        break;
                    case 6:                       // F portamento up
                        if ((arg1 & 0xF0) < 0xE0) {
                            cmd = 0x01;
                        } else {
                            cmd = 0x11;
                            arg1 >>= 4;
                        }
                        break;
                    case 7: cmd = 0x03; break;    // G tone portamento
                    case 8: cmd = 0x14; break;    // H vibrato
                    case 0xA:                     // J arpeggio
                        arg2 = arg1;
                        cmd = 0;
                        arg1 = 0;
                        break;
                    case 0xB: cmd = 0x06; break;
                    case 0xC: cmd = 0x05; break;
                    case 0xF:                     // O sample offset
                        cmd = 0x19;
                        arg2 = arg1;
                        arg1 = 0;
                        break;
                    case 0x11:                    // Q retrigger
                        cmd = 0x1F;
                        arg1 &= 0xF;
                        break;
                    case 0x12: cmd = 0x07; break; // R tremolo
                    case 0x13: {                  // S special
                        const uint8_t lo = arg1 & 0xF;
                        switch (arg1 & 0xF0) {
                        case 0x00:                // filter: F F9 / F F8
                            arg1 = uint8_t((lo == 0) - 8);
                            cmd = 0x0F;
                            break;
                        case 0x20: arg1 = lo; cmd = 0x15; break;
                        case 0xB0: cmd = 0x16; arg1 = lo; break;
                        case 0xC0: cmd = 0x18; arg1 = lo; break;
                        case 0xD0: cmd = 0x1F; arg1 = uint8_t(16 * lo); break;
                        case 0xE0: cmd = 0x1E; arg1 = lo; break;
                        default: break;           // kept as 0x13 xy
                        }
                        break;
                    }
                    case 0x14: cmd = 0x0F; break; // T tempo
                    default:
                        cmd = 0;
                        arg1 = 0;
                        break;
                    }
                    CmdCell& c = blk->cmd(0, row, int(ch));
                    c.arg2 = arg2;
                    c.cmd = cmd;
                    c.arg1 = arg1;
                }
                ptr += 2;
            }
            if (ch > maxChannel)
                maxChannel = ch;
        }
        blk->resize(0, int(maxChannel + 1));
    }

    // Instruments (samples only, at most 63).
    for (unsigned i = 0; i < hdr.insNum; ++i) {
        if (i >= 0x3F)
            break;
        f.seek(16 * int32_t(le16(&insPtrRaw[2 * i])));
        S3mInstrument si{};
        {
            uint8_t raw[0x50];
            f.read(raw, 0x50);
            std::memcpy(&si, raw, 0x50);
            si.length = uint32_t(raw[16] | (raw[17] << 8) | (raw[18] << 16) | (uint32_t(raw[19]) << 24));
            si.loopBeginLo = le16(raw + 20);
            si.loopBeginHi = le16(raw + 22);
            si.loopEndLo = le16(raw + 24);
            si.loopEndHi = le16(raw + 26);
            si.c2spd = le16(raw + 32);
        }
        if (si.type != 1 || si.pack)
            continue;
        Instrument* ins = song.instrument(i);
        // The 28-byte name is converted in place; MED passed it on without
        // a terminator, so a full-length name runs into "SCRS".
        fmt::oemToAnsi(si.name, 28);
        ins->setName(fmt::fixedString(si.name, 32));
        ins->setVolume(si.volume ? unsigned(2 * si.volume - 1) : 0);
        const bool stereoSmp = (si.flags & 2) != 0;
        const bool is16 = (si.flags & 4) != 0;
        const uint32_t frames = si.length;
        auto smp = std::make_unique<Sample>();
        smp->is16Bit = is16;
        const int channels = int(stereoSmp) + 1;
        SampleData& d = smp->detach();
        d.setNumChannels(channels);
        d.resize(int32_t(frames), true);
        d.setRange(int(si.loopBeginLo + (si.loopBeginHi << 16)), int(si.loopEndLo + (si.loopEndHi << 16)));
        d.setLoopOn(si.flags & 1);
        int finetune = 0;
        const uint8_t note = fmt::noteTableMixer().freqToNote(si.c2spd, &finetune);
        ins->setTranspose(int16_t(uint16_t(note - 37)));
        ins->setFineTune(int16_t(finetune));
        f.seek(16 * int32_t(si.memSeg[1] | (si.memSeg[2] << 8) | (si.memSeg[0] << 16)));
        if (is16) {
            // 16-bit: read interleaved per frame, without the unsigned to
            // signed conversion the 8-bit data gets (as MED).
            for (uint32_t n = 0; n < frames; ++n) {
                SampleData& sd = smp->detach();
                sd.left[n] = fmt::sampleValue(f.readLE16(), smp->is16Bit);
                if (stereoSmp)
                    sd.right[n] = fmt::sampleValue(f.readLE16(), smp->is16Bit);
            }
        } else {
            for (uint32_t m = 0; m < frames; ++m) {
                for (int n = 0; n < channels; ++n) {
                    int16_t v = int16_t(f.readS8() << 8);
                    if (hdr.fileFormat != 1)
                        v = int16_t(v ^ 0x8000);
                    smp->detach().channel(n)[m] = fmt::sampleValue(v, smp->is16Bit);
                }
            }
        }
        song.setInstrumentSample(int(i), std::move(smp));
    }

    // Song panning on when the track pans do not sum to 0.
    int sum = 0;
    for (int t = 0; t < ss->numTracks; ++t)
        sum += ss->trackPan[size_t(t)];
    ss->setFlag8(sum != 0);
}

} // namespace med
