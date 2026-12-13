// The tracker's command descriptor table (MED's g_cmdTable 0xDC0E00 ->
// g_cmdTableData 0xDC0E08, g_cmdTableCount 0xDC0E04 = 44): one 32-byte
// entry per entry of the command picker (OctaCommandSelectClass) and of the
// generated-slide dialog (EditOps::generateCmdSlide).
//
// MED filled the entries once, on first registration of the command picker
// window class (0x44CDB0, guard bit g_cmdTableInitGuard 0xDC1388), storing
// loadStr() pointers for the texts. The numbers here were read from that
// function's immediates in MED.exe; the texts stay language string ids
// (cmdName / cmdArgLabel give them through the host's string table).
#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace med {

// Argument layout of a command (CmdDesc::format & 0xF). The generated-slide
// and command-picker code switch on it.
namespace CmdFormat {
constexpr uint8_t Bytes = 0;        // arg1, arg2 independent bytes
constexpr uint8_t Arg1 = 1;         // arg1 only (arg2 = the default)
constexpr uint8_t Fixed = 2;        // no argument (arg1 / arg2 = the defaults)
constexpr uint8_t Nibbles1 = 3;     // arg1 = hi nibble | lo nibble
constexpr uint8_t Nibbles2 = 4;     // arg2 = hi nibble | lo nibble (arg1 = the default)
constexpr uint8_t SignedNibble = 5; // arg1 = signed slide nibble pair
constexpr uint8_t Word = 6;         // arg1:arg2 one 16-bit value
constexpr uint8_t Word12 = 7;       // 16-bit value, low 7 bits of arg2 dropped
constexpr uint8_t Word12Nibble = 8; // 12-bit value in arg1:arg2 hi nibble, 4 bits in arg2 lo nibble
constexpr uint8_t AsWord = 0x10;    // flag on format 0: treated as Word
constexpr uint8_t SkipZero = 0x20;  // flag on Word: a zero value writes nothing
}

// 32 bytes in MED.exe. Texts were char* (loadStr); here string ids, 0 = none.
struct CmdDesc {
    int32_t nameId;        // +0  entry text, e.g. 543 "[01] Pitch Slide Up"
    uint8_t cmd;           // +4  command byte written
    uint8_t arg1;          // +5  default / fixed arg1 (0xF1.. for the 0x0F specials)
    uint8_t arg2;          // +6  default / fixed arg2
    uint8_t format;        // +7  CmdFormat (& 0xF) | flags 0x10 / 0x20
    int32_t arg1LabelId;   // +8  label of the first argument field (0 = field disabled)
    int32_t arg2LabelId;   // +12 label of the second argument field (0 = field disabled)
    int32_t arg1Min;       // +16 range of the first field; < 0 means signed arguments
    int32_t arg1Max;       // +20
    int32_t arg2Min;       // +24 range of the second field
    int32_t arg2Max;       // +28
};

constexpr int CmdTableCount = 44;   // g_cmdTableCount (0xDC0E04)

// g_cmdTable (0xDC0E00 / data 0xDC0E08), filled as 0x44CDB0 did.
extern const std::array<CmdDesc, CmdTableCount> g_cmdTable;

// The entry for a packed command {cmd << 16 | arg1 << 8 | arg2}: the first
// Fixed entry matching all three bytes, else the first entry with that
// command byte, else 0. (0x44C4B0, the command picker's lookup; symbols.json
// classifies it in ui.dialogs; the table's owner provides it here.)
int cmdTableFind(uint32_t packedCmd);

// The entry's texts in the current language ("" for id 0).
std::string cmdName(int index);
std::string cmdArgLabel(int index, int arg);   // arg 0 or 1

} // namespace med
