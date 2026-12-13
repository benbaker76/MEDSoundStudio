// MidiDump's file methods (io.formats): .ommsg and raw .syx.
#include "med/Song.h"

#include "med/MFile.h"
#include "med/MidiSysexMsg.h"

#include <cstring>

namespace med {

namespace {

constexpr uint32_t kIdMDU0 = 0x4D445530;  // 'MDU0'
constexpr uint32_t kIdNAME = 0x4E414D45;  // 'NAME'
constexpr uint32_t kIdDATA = 0x44415441;  // 'DATA'

} // namespace

// 0x4A82F0 (symbols: MidiDump::saveOmmsg). The name is MED's char[21]:
// 20 bytes written, zero padded.
void MidiDump::saveToFile(const std::string& path, bool raw) const
{
    MFile f(path, true, false, false);
    std::lock_guard<std::mutex> guard(lock);
    if (!raw) {
        f.writeBE32(kIdMDU0);
        if (!name.empty() && name[0]) {
            char buf[20] = {};
            std::memcpy(buf, name.data(), name.size() < 20 ? name.size() : 20);
            f.writeBE32(kIdNAME);
            f.writeBE32(20);
            f.write(buf, 20);
        }
        f.writeBE32(kIdDATA);
        f.writeBE32(uint32_t(data.size()));
    }
    f.write(data.data(), int32_t(data.size()));
}

// 0x4A83D0 (symbols: MidiDump::loadOmmsg). Without the 'MDU0' header, or
// when a chunk length runs past the end, the whole file is taken as raw
// SysEx. A DATA chunk outside 1..1 MB is neither read nor skipped (MED).
void MidiDump::loadFromFile(const std::string& path)
{
    MFile f(path, false, false, false);
    const uint32_t size = uint32_t(f.getSize());
    bool rawFile = size <= 4 || f.readBE32() != kIdMDU0;
    if (!rawFile) {
        uint32_t pos = uint32_t(f.tell());
        if (pos <= size - 8) {
            for (;;) {
                const uint32_t id = f.readBE32();
                const uint32_t len = f.readBE32();
                if (len > size - pos - 8) {
                    rawFile = true;
                    break;
                }
                if (id == kIdDATA) {
                    if (len - 1 <= 0xFFFFF) {
                        resize(len);
                        std::lock_guard<std::mutex> guard(lock);
                        f.read(data.data(), int32_t(len));
                    }
                } else if (id == kIdNAME && len - 1 <= 0x13) {
                    char buf[21] = {};
                    f.read(buf, int32_t(len));
                    midiSysexSetName(*this, buf);
                } else {
                    f.skip(int32_t(len));
                }
                pos = uint32_t(f.tell());
                if (pos > size - 8)
                    break;
            }
        }
    }
    if (rawFile) {
        f.seek(0);
        resize(size);
        std::lock_guard<std::mutex> guard(lock);
        f.read(data.data(), int32_t(data.size()));
    }
}

} // namespace med
