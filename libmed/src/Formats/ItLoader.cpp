#include "Formats/ItLoader.h"

#include "Formats/FormatUtil.h"
#include "med/BinaryIO.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MixGroup.h"
#include "med/Mixer.h"
#include "med/Song.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

namespace med {

namespace {

// x86 shifts take the count modulo 32; MED's decompressors relied on the
// hardware for out-of-range widths in corrupt data.
inline uint32_t shl32(uint32_t v, unsigned n) { return v << (n & 31); }
inline uint32_t shr32(uint32_t v, unsigned n) { return v >> (n & 31); }
inline int32_t sar32(int32_t v, unsigned n) { return v >> (n & 31); }

// A compressed block: the bytes plus zero padding for the unaligned
// 16/32-bit window reads (MED read past the end of its vector).
std::vector<uint8_t> readBlock(MFile& f)
{
    const uint16_t packed = uint16_t(f.readLE16());
    std::vector<uint8_t> in(size_t(packed) + 8, 0);
    if (packed)
        f.read(in.data(), packed);
    return in;
}

} // namespace

// 0x4860C0. MED's hand-written decoder state: width (bh), shift cl =
// 8 - width (0 for 9), bit position (ch), the 8-bit accumulator (bl).
void ItLoader::decompress8(Sample& dst, MFile& f, unsigned numSamples)
{
    std::vector<uint8_t> out(0x8000);
    unsigned done = 0;
    if (!numSamples)
        return;
    for (;;) {
        const unsigned blockLen = std::min(0x8000u, numSamples - done);
        const std::vector<uint8_t> in = readBlock(f);
        const uint8_t* ptr = in.data();
        uint8_t* outp = out.data();
        uint8_t width = 9;
        uint8_t cl = 0;
        uint8_t bitPos = 0;
        uint8_t acc = 0;
        uint16_t count = uint16_t(blockLen);
        do {
            uint8_t value;
            for (;;) {
                const uint16_t word = uint16_t(ptr[0] | (ptr[1] << 8));
                int16_t v = int16_t(shr32(word, bitPos));
                uint8_t t = uint8_t(width + bitPos);
                bitPos = t & 7;
                ptr += t >> 3;
                uint8_t change;
                if (width <= 6) {
                    v = int16_t(shl32(uint16_t(v), cl));
                    if (uint8_t(v) != 0x80) {
                        value = uint8_t(sar32(int8_t(uint8_t(v)), cl));
                        break;
                    }
                    change = uint8_t(uint16_t(v) >> 8) & 7;
                    t = uint8_t(bitPos + 3);
                    bitPos = t & 7;
                    ptr += t >> 3;
                } else if (width > 8) {
                    const uint16_t w9 = uint16_t(v) & 0x1FF;
                    if (!(w9 & 0x100)) {
                        value = uint8_t(w9);
                        break;
                    }
                    change = uint8_t(w9);
                } else if (width == 8) {
                    const uint8_t b = uint8_t(v);
                    if (b < 0x7C || b > 0x83) {
                        value = b;
                        break;
                    }
                    change = uint8_t(b - 0x7C);
                } else {
                    const uint8_t b = uint8_t(2 * v);
                    if (b < 0x78 || b > 0x86) {
                        value = uint8_t(sar32(int8_t(b), cl));
                        break;
                    }
                    change = uint8_t((b >> 1) - 60);
                }
                // Width change: the new width, skipping the current one.
                const uint8_t x = uint8_t(change + 1);
                width = x < width ? x : uint8_t(x + 1);
                cl = uint8_t((width > 8) + 8 - width);
            }
            acc = uint8_t(acc + value);
            *outp++ = acc;
        } while (--count);

        SampleData& d = dst.detach();
        for (unsigned i = 0; i < blockLen; ++i)
            d.left[done + i] = fmt::sampleValue(int8_t(out[i]) << 8, dst.is16Bit);
        done += blockLen;
        if (done >= numSamples)
            break;
    }
}

// 0x486320. Same scheme in 16 bits: width up to 17, cl = 16 - width, a
// 32-bit window, an int16 accumulator.
void ItLoader::decompress16(MFile& f, Sample& dst, unsigned numSamples)
{
    std::vector<int16_t> out(0x8000);
    unsigned done = 0;
    unsigned outPos = 0;
    if (!numSamples)
        return;
    for (;;) {
        const unsigned blockBytes = std::min(0x8000u, 2 * (numSamples - done));
        const std::vector<uint8_t> in = readBlock(f);
        const uint8_t* ptr = in.data();
        int16_t* outp = out.data();
        uint8_t width = 17;
        uint8_t cl = 0;
        uint8_t bitPos = 0;
        int16_t acc = 0;
        uint16_t count = uint16_t(blockBytes >> 1);
        do {
            int16_t value;
            for (;;) {
                const uint32_t dword = uint32_t(ptr[0]) | (uint32_t(ptr[1]) << 8) | (uint32_t(ptr[2]) << 16) |
                                       (uint32_t(ptr[3]) << 24);
                uint32_t v = shr32(dword, bitPos);
                const uint8_t t = uint8_t(width + bitPos);
                ptr += t >> 3;
                bitPos = t & 7;
                uint8_t change;
                if (width <= 6) {
                    v = shl32(v, cl);
                    if (uint16_t(v) != 0x8000) {
                        value = int16_t(sar32(int16_t(uint16_t(v)), cl));
                        break;
                    }
                    change = uint8_t(((v >> 16) & 0xF) + 1);
                    // Only the position moves; the pointer catches up on
                    // the next read (MED: cl += 4 without carrying).
                    bitPos = uint8_t(bitPos + 4);
                } else if (width > 16) {
                    if (!(v & 0x10000)) {
                        value = int16_t(uint16_t(v));
                        break;
                    }
                    const uint8_t w = uint8_t(uint8_t(v) + 1);
                    cl = uint8_t(16 - w);
                    width = w;
                    continue;
                } else {
                    const uint16_t mask = uint16_t(shr32(0x10000u, cl) - 1);
                    const uint16_t bits = uint16_t(mask & v);
                    const uint16_t hi = uint16_t((mask >> 1) + 8);
                    const uint16_t lo = uint16_t(hi - 16);
                    if (bits > hi || bits <= lo) {
                        value = int16_t(sar32(int16_t(uint16_t(shl32(bits, cl))), cl));
                        break;
                    }
                    change = uint8_t(bits - lo);
                }
                width = change < width ? change : uint8_t(change + 1);
                cl = uint8_t((width > 16) + 16 - width);
            }
            acc = int16_t(acc + value);
            *outp++ = acc;
        } while (--count);

        const unsigned n = blockBytes >> 1;
        SampleData& d = dst.detach();
        for (unsigned i = 0; i < n; ++i)
            d.left[outPos++] = fmt::sampleValue(out[i], dst.is16Bit);
        done += n;
        if (done >= numSamples)
            break;
    }
}

// 0x4865A0. Called after the 'IMPM' id was read. IT instruments are not
// kept: samples become MED instruments (the pattern instrument column goes
// through the instrument's sample map), at most 63 of either.
void ItLoader::load(Song& song, MFile& f)
{
    ScopedStatus status(loadStr(305));
    song.appendSubSong(true);
    SubSong* ss = song.curSubSong;

    char name[27];
    {
        char raw[28];
        f.read(raw, 28);
        std::memcpy(name, raw, 26);
        name[26] = 0;
    }
    ss->setName(name);
    const int ordNum = uint16_t(f.readLE16());
    int insNum = uint16_t(f.readLE16());
    int smpNum = uint16_t(f.readLE16());
    const int patNum = uint16_t(f.readLE16());
    f.readLE16();
    const uint16_t cmwt = uint16_t(f.readLE16());
    const uint16_t flags = uint16_t(f.readLE16());
    if (flags & 1)
        ss->flags |= 4;
    else
        ss->flags &= uint8_t(~4);
    const uint16_t special = uint16_t(f.readLE16());
    ss->setSongVolume(uint8_t(f.readU8() >> 1));
    ss->setMasterVolume(int16_t(4 * f.readU8()));
    ss->setLinesPerBeat(4);
    ss->setTicksPerLine(f.readU8());
    ss->setTempo(f.readU8());
    const int8_t sep = f.readS8();
    int8_t stereoSep;
    if (sep > 120)
        stereoSep = 0;
    else if (sep > 112)
        stereoSep = -1;
    else if (sep > 96)
        stereoSep = -2;
    else
        stereoSep = int8_t((sep > 64) - 4);
    if (ss->mixGroups) {
        if (MixGroup* g = ss->mixGroups->group(0))
            g->stereoSep = stereoSep;
    }
    f.readU8();
    const uint16_t msgLength = uint16_t(f.readLE16());
    const int32_t msgOffset = int32_t(f.readLE32());
    f.readLE32();
    for (int i = 0; i < 64; ++i) {
        const int8_t pan = f.readS8();
        if (pan < 0)
            ss->setTrackVolume(i, 0);
        const int p = pan & 0x7F;
        if (p <= 64)
            ss->setTrackPan(i, int8_t((p - 32) / 2));
    }
    for (int j = 0; j < 64; ++j) {
        const uint8_t vol = f.readU8();
        if (ss->trackVolume[size_t(j)])
            ss->setTrackVolume(j, vol);
    }
    ss->appendSection(0);
    auto psOwned = std::make_unique<PlaySeq>();
    PlaySeq* ps = psOwned.get();
    ss->appendPlaySeq(std::move(psOwned));
    for (int i = 0; i < ordNum; ++i) {
        const int o = f.readU8();
        if (o < patNum) {
            auto e = std::make_unique<PlaySeqEntry>();
            e->value = o;
            e->type = 0;
            ps->entries.push_back(std::move(e));
        }
    }

    // Per IT instrument: note map [120] then sample map [120] (MED's stack
    // layout; lookups with notes >= 120 read the next entry, so the table
    // has a zero tail). Defaults: note k -> k, sample = the instrument's
    // own 0-based index; the file's sample map holds 1-based numbers.
    std::vector<uint8_t> maps(63 * 240 + 256, 0);
    std::vector<uint8_t> sampleUsed(63);
    for (int i = 0; i < 63; ++i) {
        for (int k = 0; k < 120; ++k) {
            maps[size_t(240 * i + k)] = uint8_t(k);
            maps[size_t(240 * i + 120 + k)] = uint8_t(i);
        }
        sampleUsed[size_t(i)] = cmwt < 0x200 || !insNum;
    }
    std::vector<uint32_t> insPtr, smpPtr, patPtr;
    readUInt32Vector(insPtr, f, unsigned(insNum));
    readUInt32Vector(smpPtr, f, unsigned(smpNum));
    readUInt32Vector(patPtr, f, unsigned(patNum));
    if (insNum >= 63)
        insNum = 63;
    if (smpNum >= 63)
        smpNum = 63;
    if (insNum && cmwt >= 0x200) {
        for (int i = 0; i < insNum; ++i) {
            f.seek(int32_t(insPtr[size_t(i)]));
            f.skip(64);
            for (int k = 0; k < 120; ++k) {
                maps[size_t(240 * i + k)] = f.readU8();
                const uint8_t s = f.readU8();
                if (s && s < 0x3F) {
                    maps[size_t(240 * i + 120 + k)] = s;
                    sampleUsed[size_t(s - 1)] = 1;
                }
            }
        }
    }

    // The song message: CR -> CR LF, OEM -> ANSI, into the annotation.
    if ((special & 1) && msgLength) {
        f.seek(msgOffset);
        std::vector<char> buf(msgLength, 0);
        f.read(buf.data(), int32_t(msgLength));
        buf[size_t(msgLength - 1)] = 0;
        unsigned total = msgLength;
        for (const char* c = buf.data(); *c; ++c)
            if (*c == 13)
                ++total;
        std::vector<char> text(total, 0);
        char* o = text.data();
        for (const char* c = buf.data(); *c; ++c) {
            if (*c == 13) {
                *o++ = 13;
                *o++ = 10;
            } else {
                *o++ = *c;
            }
        }
        *o = 0;
        fmt::oemToAnsi(text.data(), total - 1);
        song.annotation = text.data();
    }

    // Pattern decoding state (MED's stack arrays): per channel the last
    // mask, note, instrument, volume, command and parameter persist from
    // pattern to pattern; the D and volume-column slide memories are
    // cleared per pattern.
    uint8_t lastMask[64] = {}, lastNote[64] = {}, lastIns[64] = {}, lastVol[64] = {};
    uint8_t lastCmd[64] = {}, lastParam[64] = {}, dMemory[64], volMemory[64];
    int maxTracks = 1;
    for (int p = 0; p < patNum; ++p) {
        if (!patPtr[size_t(p)]) {
            ss->appendBlock(std::make_unique<Block>(64, 1, 1));
            continue;
        }
        f.seek(int32_t(patPtr[size_t(p)]));
        uint16_t bytesRead = 0;
        const uint16_t packedLen = uint16_t(f.readLE16());
        const uint16_t rows = uint16_t(f.readLE16());
        f.readLE32();
        auto blkOwned = std::make_unique<Block>(rows, 64, 2);
        Block* blk = blkOwned.get();
        ss->appendBlock(std::move(blkOwned));
        int used = 1;
        std::memset(dMemory, 0, sizeof dMemory);
        std::memset(volMemory, 0, sizeof volMemory);
        int row = 0;
        if (rows) {
            for (;;) {
                if (bytesRead >= packedLen)
                    break;
                uint8_t cv = f.readU8();
                while (cv) {
                    if (++bytesRead >= packedLen)
                        break;
                    const int ch = (cv - 1) & 0x3F;
                    uint8_t mask;
                    if (!(cv & 0x80)) {
                        mask = lastMask[ch];
                    } else {
                        mask = f.readU8();
                        ++bytesRead;
                        lastMask[ch] = mask;
                    }
                    NoteCell& nc = blk->note(row, ch);
                    CmdCell& fx = blk->cmd(0, row, ch);
                    CmdCell& vc = blk->cmd(1, row, ch);
                    if (mask & 1) {
                        lastNote[ch] = f.readU8();
                        ++bytesRead;
                        mask |= 0x10;
                    }
                    if (mask & 2) {
                        lastIns[ch] = f.readU8();
                        ++bytesRead;
                        mask |= 0x20;
                    }
                    if (mask & 4) {
                        lastVol[ch] = f.readU8();
                        ++bytesRead;
                        mask |= 0x40;
                    }
                    if (mask & 8) {
                        lastCmd[ch] = f.readU8();
                        lastParam[ch] = f.readU8();
                        bytesRead = uint16_t(bytesRead + 2);
                        mask |= 0x80;
                    }
                    if (mask & 0x10) {
                        const uint8_t n = lastNote[ch];
                        if (n == 0xFF || n == 0xFE || n == 0xFC) {
                            nc.note = 0x80;
                        } else {
                            int insIdx = lastIns[ch];
                            if (insIdx)
                                --insIdx;
                            uint8_t mapped = maps[size_t(240 * insIdx + n)];
                            if (mapped >= 12) {
                                if (mapped < 0x54) {
                                    nc.note = uint8_t(mapped - 11);
                                } else if (mapped <= 0x77) {
                                    for (unsigned k = unsigned(uint8_t(mapped - 60)) / 12; k; --k)
                                        mapped = uint8_t(mapped - 12);
                                    nc.note = uint8_t(mapped + 1);
                                }
                            }
                        }
                        if (nc.note && ch >= used)
                            used = ch + 1;
                    }
                    if (mask & 0x20) {
                        const uint8_t ins = lastIns[ch];
                        if (uint8_t(ins - 1) <= 0x3E)
                            nc.instr = maps[size_t(120 + 240 * (ins - 1) + lastNote[ch])];
                        if (nc.instr && ch >= used)
                            used = ch + 1;
                    }
                    if (mask & 0x40) {
                        const uint8_t v = lastVol[ch];
                        if (v <= 0x40) {
                            vc.cmd = 0x0C;
                            vc.arg1 = v ? uint8_t(2 * v - 1) : 0;
                        } else if (uint8_t(v + 0x80) <= 0x40) {
                            vc.cmd = 0x2E;           // panning 128..192
                            vc.arg1 = uint8_t((v >> 1) - 16);
                        } else if (uint8_t(v - 65) <= 9) {
                            vc.cmd = 0x1B;           // fine volume up
                            vc.arg2 = 0;
                            if (v == 65) {
                                vc.arg1 = volMemory[ch];
                            } else {
                                volMemory[ch] = uint8_t(v - 65);
                                vc.arg1 = uint8_t(v - 65);
                            }
                        } else if (uint8_t(v - 75) <= 9) {
                            vc.cmd = 0x1A;           // fine volume down
                            vc.arg2 = 0;
                            if (v == 75) {
                                vc.arg1 = volMemory[ch];
                            } else {
                                volMemory[ch] = uint8_t(v - 75);
                                vc.arg1 = uint8_t(v - 75);
                            }
                        } else if (uint8_t(v - 85) <= 9) {
                            vc.cmd = 0x0D;           // volume slide up
                            vc.arg2 = 0;
                            if (v == 85) {
                                vc.arg1 = volMemory[ch];
                            } else {
                                volMemory[ch] = uint8_t(v - 85);
                                vc.arg1 = uint8_t(v - 85);
                            }
                        } else if (uint8_t(v - 95) <= 9) {
                            vc.cmd = 0x0D;           // volume slide down
                            vc.arg2 = 0;
                            if (v == 95) {
                                vc.arg1 = uint8_t(16 * volMemory[ch]);
                            } else {
                                volMemory[ch] = uint8_t(v - 95);
                                vc.arg1 = uint8_t(16 * (v - 95));
                            }
                        }
                        if (ch >= used)
                            used = ch + 1;
                    }
                    if (mask & 0x80) {
                        uint8_t param = lastParam[ch];
                        switch (lastCmd[ch]) {
                        case 1: fx.cmd = 0x09; fx.arg1 = param; break;
                        case 2: fx.cmd = 0x0B; fx.arg1 = param; break;
                        case 3: fx.cmd = 0x1D; fx.arg1 = param; break;
                        case 4: {
                            if (param)
                                dMemory[ch] = param;
                            else
                                param = dMemory[ch];
                            const uint8_t lo = param & 0xF;
                            if (lo == 0 || (param & 0xF0) == 0) {
                                fx.cmd = 0x0D;
                                fx.arg1 = param;
                            } else if (lo == 0xF) {
                                fx.cmd = 0x1A;
                                fx.arg1 = uint8_t(param >> 4);
                            } else if ((param & 0xF0) == 0xF0) {
                                fx.cmd = 0x1B;
                                fx.arg1 = lo;
                            } else {
                                fx.cmd = 0x0D;
                                fx.arg1 = param;
                            }
                            break;
                        }
                        case 5: fx.cmd = 0x02; fx.arg2 = 0; fx.arg1 = param; break;
                        case 6: fx.cmd = 0x01; fx.arg2 = 0; fx.arg1 = param; break;
                        case 7: fx.cmd = 0x03; fx.arg2 = 0; fx.arg1 = param; break;
                        case 8:
                            // Old effects (flags bit 4): 0x04, else 0x14.
                            fx.cmd = uint8_t((~flags & 0x10) | 4);
                            fx.arg2 = 0;
                            fx.arg1 = param;
                            break;
                        case 0xA: fx.cmd = 0; fx.arg1 = 0; fx.arg2 = param; break;
                        case 0xB: fx.cmd = 0x06; fx.arg2 = 0; fx.arg1 = param; break;
                        case 0xC: fx.cmd = 0x05; fx.arg2 = 0; fx.arg1 = param; break;
                        case 0xF: fx.cmd = 0x19; fx.arg1 = 0; fx.arg2 = param; break;
                        case 0x12: fx.cmd = 0x07; fx.arg2 = 0; fx.arg1 = param; break;
                        case 0x13:
                            switch (param & 0xF0) {
                            case 0xB0: fx.cmd = 0x16; fx.arg2 = 0; fx.arg1 = param & 0xF; break;
                            case 0xC0: fx.cmd = 0x1C; fx.arg2 = 0; fx.arg1 = param & 0xF; break;
                            case 0xE0: fx.cmd = 0x1E; fx.arg2 = 0; fx.arg1 = param & 0xF; break;
                            default: break;
                            }
                            break;
                        case 0x14: fx.cmd = 0x0F; fx.arg2 = 0; fx.arg1 = param; break;
                        default: break;
                        }
                    }
                    cv = f.readU8();
                }
                if (++row >= rows)
                    break;
            }
        }
        if (used > maxTracks)
            maxTracks = used;
        blk->resize(0, used);
    }
    ss->setNumTracks(unsigned(maxTracks));

    for (int s = 0; s < smpNum; ++s) {
        Instrument* ins = song.instrument(unsigned(s));
        if (!smpPtr[size_t(s)] || !sampleUsed[size_t(s)])
            continue;
        f.seek(int32_t(smpPtr[size_t(s)]));
        if (f.readBE32() != 0x494D5053)  // 'IMPS'
            continue;
        f.skip(13);
        f.readU8();
        const uint8_t sflags = f.readU8();
        const uint8_t vol = f.readU8();
        ins->setVolume(vol ? unsigned(2 * vol - 1) : 0);
        char sname[27];
        f.read(sname, 26);
        sname[26] = 0;
        ins->setName(sname);
        const uint8_t cvt = f.readU8();
        f.readU8();
        const uint32_t length = f.readLE32();
        const uint32_t loopBegin = f.readLE32();
        const uint32_t loopEnd = f.readLE32();
        // C5Speed truncated to 16 bits (movzx ax) before the note lookup.
        const uint16_t c5speed = uint16_t(f.readLE32());
        int finetune = 0;
        const uint8_t note = fmt::noteTableMixer().freqToNote(c5speed, &finetune);
        ins->setTranspose(int16_t(uint16_t(note - 37)));
        ins->setFineTune(int16_t(finetune));
        f.readLE32();
        f.readLE32();
        const uint32_t dataPtr = f.readLE32();
        f.readLE32();
        if (!length || !dataPtr)
            continue;
        f.seek(int32_t(dataPtr));
        const bool is16 = (sflags & 2) != 0;
        auto smp = std::make_unique<Sample>();
        smp->is16Bit = is16;
        SampleData& d = smp->detach();
        d.setNumChannels(1);
        d.resize(int32_t(length), true);
        if (sflags & 8) {
            if (is16)
                decompress16(f, *smp, length);
            else
                decompress8(*smp, f, length);
        } else if (is16) {
            int acc = 0;
            for (uint32_t n = 0; n < length; ++n) {
                int v = (cvt & 2) ? f.readBE16() : uint16_t(f.readLE16());
                if (!(cvt & 1))
                    v -= 0x8000;
                if (cvt & 4) {
                    acc += v;
                    v = acc;
                }
                smp->detach().left[n] = fmt::sampleValue(int16_t(v), smp->is16Bit);
            }
        } else {
            // MED tested cvt bit 3 (not IT's delta bit 2) for 8-bit deltas.
            int8_t acc = 0;
            for (uint32_t n = 0; n < length; ++n) {
                int8_t b = f.readS8();
                if (!(cvt & 1))
                    b = int8_t(b + 0x80);
                if (cvt & 8) {
                    acc = int8_t(acc + b);
                    b = acc;
                }
                smp->detach().left[n] = fmt::sampleValue(b << 8, smp->is16Bit);
            }
        }
        song.setInstrumentSample(s, std::move(smp));
        song.setSampleLoop(unsigned(s), int(loopBegin), int(loopEnd - loopBegin), (sflags & 0x10) != 0);
        song.sample(s)->setPingPong((sflags & 0x40) != 0);
    }
}

} // namespace med
