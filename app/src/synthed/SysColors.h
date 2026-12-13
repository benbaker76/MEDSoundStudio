// GetSysColor for the synth editor's controls: the Windows colour indices
// MED's GDI code asked for, answered by the window theme (win.slint's Win
// global), so the controls follow the Light / Dark theme as the Slint
// widgets around them do.
#pragma once

#include <cstdint>

namespace synthed {

constexpr int COLOR_WINDOW = 5;
constexpr int COLOR_WINDOWTEXT = 8;
constexpr int COLOR_HIGHLIGHT = 13;
constexpr int COLOR_BTNFACE = 15;
constexpr int COLOR_GRAYTEXT = 17;

// 0xRRGGBB.
uint32_t SysColor(int index);
// GDI's R2_NOT / DSTINVERT on a colour.
inline uint32_t Inverted(uint32_t rgb) { return ~rgb & 0xFFFFFF; }

} // namespace synthed
