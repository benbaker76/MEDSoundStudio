// The HighLife state Mixer::fillBuffer (0x4825B0) reads directly from
// CHighLife: whether a VSTi hosted inside HighLife is active (+976772 the
// AEffect*, +976776 its active flag). The adapter here is the stub
// (no upstream HighLife source in the tree): nothing is ever hosted.
// When the real adapter arrives, this belongs with it.
#include "med/HighLife.h"

namespace med {

bool HighLifeInstrument::hostedPluginActive() const
{
    return false;
}

} // namespace med
