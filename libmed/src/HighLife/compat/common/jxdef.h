// jxdef.h: replaces third_party/highlife/MemStream/jxdef.h (not staged; see
// cmake/HighLifePatch.cmake). The original defines its integer types with
// MSVC's __int64 and an x86 inline-assembly _rdtsc() that neither GCC nor
// 64-bit MSVC compile; nothing in the HighLife engine uses _rdtsc.
#pragma once

#include <cstdint>

typedef unsigned char byte;
typedef unsigned short word;
typedef uint32_t dword;
typedef uint64_t qword;
