// The counter Instrument and Sample ids come from (med/Sample.h).
#include "med/Sample.h"

#include <atomic>

namespace med {

namespace {

// g_nextInstrumentId (dword_DC09C0), statically 68 in MED.exe.
std::atomic<int32_t> g_nextInstrumentId{68};

} // namespace

int32_t nextUniqueId()
{
    return g_nextInstrumentId.fetch_add(1);
}

} // namespace med
