#include "med/ScanConvertOldVolToNew.h"

#include "med/Song.h"

namespace med {

// 0x46BB90 (symbols: ScanConvertOldVolToNew::processCmd)
// Old songs stored command 0x0C volumes 0..64 (BCD unless the song's hex
// volume flag is set) in arg1, or already the new form in arg2.
void ScanConvertOldVolToNew::visitCmd(CmdCell& cmd)
{
    if (cmd.cmd != 0x0C)
        return;
    uint8_t v = cmd.arg2;
    if (!v) {
        int32_t vol = cmd.arg1;
        if (!uint8_t(vol))
            return;
        if (!hexVolumes) {
            vol = (vol & 0xF) + 10 * (uint8_t(vol) >> 4);
            if (vol >= 64)
                vol = 64;
        }
        v = uint8_t(2 * vol - 1);
    }
    cmd.arg2 = 0;
    cmd.arg1 = v;
}

} // namespace med
