// SynthSound / SynthWave methods (med/SynthSound.h) that are not inline.
#include "med/SynthSound.h"
#include "med/Host.h"

#include <cstring>

namespace med {

// 0x4A3100: memmove of src.data[from, to) to data[dstPos]. No range checks.
void SynthWave::copyRange(int dstPos, const SynthWave& src, int from, int to)
{
    std::memmove(data.data() + dstPos, src.data.data() + from, size_t(2 * (to - from)));
}

// 0x4A4CF0
SynthWave* SynthSound::getCurrentWave()
{
    if (uint32_t(currentWave) >= waves.size())
        return nullptr;
    return &waves[size_t(currentWave)];
}

// 0x434A20. MED's "W:" loop prints the byte at volTable[i] with i the end
// value of the first loop (volTableLen) for every entry, not the waveform
// table: kept as it was (debug output only). With volTableLen 128 that byte
// is the first one of wfTable, which follows volTable in MED's object.
void SynthSound::dump() const
{
    debugTrace("SynthSound: volspeed=%d, wfspeed=%d, currwf=%d\n", volSpeed, wfSpeed, currentWave);
    debugTrace("V: [");
    uint32_t i;
    for (i = 0; i < uint32_t(volTableLen); ++i)
        debugTrace("%d ", volTable[i]);
    debugTrace("\nW: [");
    const uint8_t stale = i < 128 ? volTable[i] : i < 256 ? wfTable[i - 128] : 0;
    for (uint32_t j = 0; j < uint32_t(wfTableLen); ++j)
        debugTrace("%d ", stale);
    debugTrace("]\n");
}

} // namespace med
