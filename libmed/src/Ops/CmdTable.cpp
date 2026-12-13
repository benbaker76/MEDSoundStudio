// g_cmdTable: the values MED's 0x44CDB0 stored into g_cmdTableData
// (0xDC0E08..0xDC1387), read from its mov immediates in MED.exe. Text ids
// are language strings (en 540 "[00] No Command/Arpeggio" .. 631 "Pan
// Position: "); 559..561 ("[07] Tremolo") exist but have no entry, and
// entry 2 reuses 545 as its second label where 548 would be expected.
#include "med/CmdTable.h"

#include "med/Host.h"

namespace med {

// {nameId, cmd, arg1, arg2, format, arg1LabelId, arg2LabelId, arg1Min, arg1Max, arg2Min, arg2Max}
const std::array<CmdDesc, CmdTableCount> g_cmdTable = {{
    {540, 0x00, 0x00, 0x00, 0x04, 541, 542, 0, 15, 0, 15},  //  0
    {543, 0x01, 0x00, 0x00, 0x10, 544, 545, 0, 255, 0, 255},  //  1
    {546, 0x02, 0x00, 0x00, 0x10, 547, 545, 0, 255, 0, 255},  //  2
    {549, 0x03, 0x00, 0x00, 0x10, 550, 551, 0, 255, 0, 255},  //  3
    {552, 0x04, 0x00, 0x00, 0x03, 553, 554, 0, 15, 0, 15},  //  4
    {555, 0x05, 0x00, 0x00, 0x05, 556, 0, -15, 15, 0, 0},  //  5
    {557, 0x06, 0x00, 0x00, 0x05, 558, 0, -15, 15, 0, 0},  //  6
    {562, 0x08, 0x00, 0x00, 0x03, 563, 564, 0, 15, 0, 15},  //  7
    {565, 0x09, 0x00, 0x00, 0x01, 566, 0, 1, 31, 0, 0},  //  8
    {567, 0x0B, 0x00, 0x00, 0x01, 568, 0, 0, 255, 0, 0},  //  9
    {569, 0x0C, 0x00, 0x00, 0x01, 570, 0, 0, 127, 0, 0},  // 10
    {571, 0x0D, 0x00, 0x00, 0x05, 572, 0, -15, 15, 0, 0},  // 11
    {573, 0x0E, 0x00, 0x00, 0x01, 574, 0, 0, 255, 0, 0},  // 12
    {575, 0x0F, 0x00, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 13
    {576, 0x0F, 0x00, 0x00, 0x01, 577, 0, 11, 240, 0, 0},  // 14
    {578, 0x0F, 0xF1, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 15
    {579, 0x0F, 0xF2, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 16
    {580, 0x0F, 0xF3, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 17
    {581, 0x0F, 0xF4, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 18
    {582, 0x0F, 0xF5, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 19
    {583, 0x0F, 0xFD, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 20
    {584, 0x0F, 0xFE, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 21
    {585, 0x0F, 0xFF, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 22
    {586, 0x11, 0x00, 0x00, 0x01, 587, 0, 0, 255, 0, 0},  // 23
    {588, 0x12, 0x00, 0x00, 0x01, 589, 0, 0, 255, 0, 0},  // 24
    {590, 0x14, 0x00, 0x00, 0x03, 591, 592, 0, 15, 0, 15},  // 25
    {593, 0x15, 0x00, 0x00, 0x01, 594, 0, -8, 7, 0, 0},  // 26
    {595, 0x16, 0x00, 0x00, 0x01, 596, 0, 0, 255, 0, 0},  // 27
    {597, 0x18, 0x00, 0x00, 0x01, 598, 0, 0, 255, 0, 0},  // 28
    {599, 0x19, 0x00, 0x00, 0x06, 600, 0, 0, 32767, 0, 0},  // 29
    {601, 0x1A, 0x00, 0x00, 0x07, 602, 0, 0, 4095, 0, 0},  // 30
    {603, 0x1B, 0x00, 0x00, 0x07, 604, 0, 0, 4095, 0, 0},  // 31
    {605, 0x1D, 0x00, 0x00, 0x01, 606, 0, 0, 255, 0, 0},  // 32
    {607, 0x1E, 0x00, 0x00, 0x01, 608, 0, 0, 255, 0, 0},  // 33
    {609, 0x1F, 0x00, 0x00, 0x03, 610, 611, 0, 15, 0, 15},  // 34
    {612, 0x20, 0x00, 0x00, 0x02, 0, 0, 0, 0, 0, 0},  // 35
    {613, 0x20, 0x00, 0x00, 0x26, 614, 0, -32768, 32767, 0, 0},  // 36
    {615, 0x21, 0x00, 0x00, 0x01, 616, 0, 0, 255, 0, 0},  // 37
    {617, 0x22, 0x00, 0x00, 0x01, 618, 0, 0, 255, 0, 0},  // 38
    {619, 0x23, 0x00, 0x00, 0x00, 620, 621, 0, 255, 0, 255},  // 39
    {622, 0x24, 0x00, 0x00, 0x06, 623, 0, 0, 32767, 0, 0},  // 40
    {624, 0x25, 0x00, 0x00, 0x08, 625, 626, 0, 4095, 0, 2},  // 41
    {627, 0x29, 0x00, 0x00, 0x00, 628, 629, 0, 255, 0, 255},  // 42
    {630, 0x2E, 0x00, 0x00, 0x01, 631, 0, -16, 16, 0, 0},  // 43
}};

// 0x44C4B0
int cmdTableFind(uint32_t packedCmd)
{
    const int32_t cmd = int32_t(packedCmd) >> 16;
    for (int i = 0; i < CmdTableCount; ++i) {
        const CmdDesc& d = g_cmdTable[size_t(i)];
        if ((d.format & 0xF) == CmdFormat::Fixed && d.cmd == cmd && d.arg1 == uint8_t(packedCmd >> 8) &&
            d.arg2 == uint8_t(packedCmd))
            return i;
    }
    for (int i = 0; i < CmdTableCount; ++i)
        if (g_cmdTable[size_t(i)].cmd == cmd)
            return i;
    return 0;
}

std::string cmdName(int index)
{
    const int32_t id = g_cmdTable[size_t(index)].nameId;
    return id ? loadStr(id) : std::string();
}

std::string cmdArgLabel(int index, int arg)
{
    const CmdDesc& d = g_cmdTable[size_t(index)];
    const int32_t id = arg == 0 ? d.arg1LabelId : d.arg2LabelId;
    return id ? loadStr(id) : std::string();
}

} // namespace med
