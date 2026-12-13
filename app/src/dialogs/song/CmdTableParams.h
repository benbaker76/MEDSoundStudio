// CmdTable's argument packing for the command picker (OctaCommandSelectClass)
// and the slide generator: a packed command is cmd << 16 | arg1 << 8 | arg2;
// the picker shows one or two numbers laid out per the entry's format
// (med::CmdFormat, g_cmdTable +7 & 0xF). findIndex (0x44C4B0) is libmed's
// med::cmdTableFind.
#pragma once

#include <cstdint>

namespace song {

// 0x44C530 CmdTable::decodeParams: the field values of a packed command
// for entry `index` (a = first field, b = second), clamped to the entry's
// ranges; a negative range minimum makes the bytes signed.
void CmdTable_decodeParams(int index, int packed, int* a, int* b);
// 0x44C640 CmdTable::encodeParams: the packed command for field values.
int CmdTable_encodeParams(int a, uint8_t b, int index);

} // namespace song
