// FireRangeOpArea (FireRangeOpArea_wndProc 0x4440A0): RangeOpArea with the
// strings 679..682 ("All songs" .. "Current track") and 683 ("Selection"),
// one box when the style has bit 0. The find / replace dialog (155: 1359).
#pragma once

#include "framework/RangeOpArea.h"

namespace framework {

class FireRangeOpArea : public RangeOpArea {
public:
    FireRangeOpArea() : RangeOpArea(679, 683) {}
};

} // namespace framework
