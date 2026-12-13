// symbols.json's EditClipboard:: methods are EditOps's (the same 64-byte
// object at g_app+2564, ctor 0x442DE0): see med/EditOps.h.
#pragma once

#include "med/EditOps.h"

namespace med {

using EditClipboard = EditOps;

} // namespace med
