// The HighLife state Mixer::fillBuffer (0x4825B0) reads directly from
// CHighLife: whether a VSTi hosted inside HighLife is active (+976772 the
// AEffect*, +976776 its active flag). HighLife's VST-hosting feature
// (HighLifeVstHost.cpp) is not built into libmed, so nothing is ever hosted.
#include "med/HighLife.h"

namespace med {

bool HighLifeInstrument::hostedPluginActive() const
{
    return false;
}

} // namespace med
