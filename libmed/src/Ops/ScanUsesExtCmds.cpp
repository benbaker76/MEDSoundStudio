#include "med/ScanUsesExtCmds.h"

#include "med/Song.h"

namespace med {

// 0x49E430 (not in symbols.json; ScanUsesExtCmds vftable 0xB5FF3C slot 0)
void ScanUsesExtCmds::visitCmd(CmdCell& cmd)
{
    const uint8_t c = cmd.cmd;
    const bool nonZero = (c == 0 || c == 0x19 || c == 0x0C) ? cmd.arg1 != 0 : cmd.arg2 != 0;
    if (nonZero)
        found = true;
}

} // namespace med
