#include "dialogs/song/CmdTableParams.h"

#include <med/CmdTable.h>

namespace song {

// 0x44C530
void CmdTable_decodeParams(int index, int packed, int* a, int* b)
{
    const med::CmdDesc& e = med::g_cmdTable[size_t(index)];
    int v5 = (packed >> 8) & 0xFF;
    int a2 = packed & 0xFF;
    if (e.arg1Min < 0)
        v5 = int8_t(v5);
    if (e.arg2Min < 0)
        a2 = int8_t(a2);
    switch (e.format & 0xF) {
    case 0:
        *a = v5;
        *b = a2;
        break;
    case 1:
        *a = v5;
        *b = e.arg2;
        break;
    case 2:
        *a = e.arg1;
        *b = e.arg2;
        break;
    case 3:
        *a = v5 >> 4;
        *b = v5 & 0xF;
        break;
    case 4:
        *a = a2 >> 4;
        *b = a2 & 0xF;
        break;
    case 5:
        if (v5 & 0xF0)
            *a = v5 >> 4;
        else
            *a = -v5;
        *b = e.arg2;
        break;
    case 6:
        *a = v5 + (a2 << 8);
        break;
    case 7:
        *a = ((unsigned(a2) >> 7) & 1) + 2 * v5;
        *b = e.arg2;
        break;
    case 8:
        *a = (16 * v5) | (a2 >> 4);
        *b = a2 & 0xF;
        break;
    default:
        break;
    }
    // MED: a below the minimum or above the maximum is set to that bound
    if (*a < e.arg1Min)
        *a = e.arg1Min;
    else if (*a > e.arg1Max)
        *a = e.arg1Max;
    if (*b < e.arg2Min)
        *b = e.arg2Min;
    else if (*b > e.arg2Max)
        *b = e.arg2Max;
}

// 0x44C640
int CmdTable_encodeParams(int a, uint8_t b, int index)
{
    const med::CmdDesc& e = med::g_cmdTable[size_t(index)];
    const int cmd = e.cmd << 16;
    switch (e.format & 0xF) {
    case 0: return b | (uint8_t(a) << 8) | cmd;
    case 1: return e.arg2 | (uint8_t(a) << 8) | cmd;
    case 2: return e.arg2 | (e.arg1 << 8) | cmd;
    case 3: return e.arg2 | (((b & 0xF) | (16 * (a & 0xF))) << 8) | cmd;
    case 4: return (b & 0xF) | (16 * ((a & 0xF) | (16 * e.arg1))) | cmd;
    case 5: return (a < 0 ? (-a & 0xF) << 8 : (a & 0xF) << 12) | cmd;
    case 6: return uint16_t(a) | cmd;
    case 7: return (((a & 1) | (2 * uint8_t(a >> 1))) << 7) | cmd;
    case 8: return (b & 0xF) | (16 * (a & 0xFFF)) | cmd;
    default: return cmd;
    }
}

} // namespace song
