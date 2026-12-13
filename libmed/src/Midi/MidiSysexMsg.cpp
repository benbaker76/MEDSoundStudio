// MidiSysexMsg (0x434270..0x434450) = core.song's MidiDump. MED's busy
// event (+32), taken around every access, is MidiDump::lock.
#include "med/MidiSysexMsg.h"

#include "med/Host.h"

#include <cstring>
#include <mutex>

namespace med {

// 0x4342A0: strncpy 20, byte 19 = 0, then control 1465 refreshed. (MED
// took no lock here.)
void midiSysexSetName(MidiSysexMsg& m, const std::string& name)
{
    m.name.assign(name.c_str(), strnlen(name.c_str(), 19));
    host().refreshControl(1465);
}

// 0x4342E0
void midiSysexZeroData(MidiSysexMsg& m)
{
    std::lock_guard<std::mutex> g(m.lock);
    std::fill(m.data.begin(), m.data.end(), uint8_t(0));
}

// 0x434320
void midiSysexFreeData(MidiSysexMsg& m)
{
    std::lock_guard<std::mutex> g(m.lock);
    std::vector<uint8_t>().swap(m.data);
}

// 0x434360
uint8_t midiSysexByteAt(const MidiSysexMsg& m, unsigned i)
{
    std::lock_guard<std::mutex> g(m.lock);
    if (i < m.data.size())
        return m.data[i];
    return 0;
}

// 0x4343A0: only when size > count and pos + count <= size.
void midiSysexErase(MidiSysexMsg& m, int pos, unsigned count)
{
    std::lock_guard<std::mutex> g(m.lock);
    unsigned size = unsigned(m.data.size());
    if (size > count && unsigned(pos) + count <= size) {
        int tail = int(size) - pos - int(count);
        if (tail > 0)
            std::memmove(m.data.data() + pos, m.data.data() + pos + count, size_t(tail));
        m.data.resize(size - count);
    }
}

// 0x434400 prepareHeader (claimed the event and filled a MIDIHDR with
// lpData / dwBufferLength / dwBytesRecorded = size) / 0x434450
// unprepareHeader (released it): the port copies the bytes under the lock.
std::vector<uint8_t> midiSysexSnapshot(const MidiSysexMsg& m)
{
    std::lock_guard<std::mutex> g(m.lock);
    return m.data;
}

} // namespace med
