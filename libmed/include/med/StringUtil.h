// Small string helpers of MED's util module.
#pragma once

#include <string_view>

namespace med {

// 0x487BF0: "0x"/"0X" + hex digits (either case; stops at the first
// non-hex-digit, isxdigit), else an optional '-' and decimal digits (stops
// at the first non-digit). No whitespace skipping, no overflow check: the
// int32 wraps as MED's did. Empty / no digits gives 0. MED took a
// NUL-terminated char*; the view ends the same way.
int parseIntDecOrHex(std::string_view s);

} // namespace med
