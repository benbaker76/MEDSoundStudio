// Small helpers shared by io.mmd's sources (private to io.mmd).
#pragma once

#include "med/MFile.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace med::mmd {

// PtrVector::addUnique (0x460B40) on MED's MsgLog: append unless present.
inline void addUnique(std::vector<std::string>& v, const std::string& s)
{
    if (std::find(v.begin(), v.end(), s) == v.end())
        v.push_back(s);
}

// A C string held in a fixed buffer: up to the first NUL, at most n bytes.
inline std::string cString(const char* p, size_t n)
{
    const void* z = std::memchr(p, 0, n);
    return std::string(p, z ? size_t(static_cast<const char*>(z) - p) : n);
}

// MED's pattern for strings in the file: a std::vector<uint8_t> of `len`
// zero bytes, MFile::read into it, then the data used as a C string.
// MED read through &v[0], which with len 0 is the CRT's invalid-parameter
// abort; the port reads nothing then. A string without a NUL inside the
// buffer ran on past it in MED; the port stops at the buffer's end.
inline std::string readCString(MFile& f, uint32_t len)
{
    if (len == 0)
        return {};
    std::vector<char> buf(len);
    f.read(buf);
    return cString(buf.data(), buf.size());
}

// Word alignment of the saver's running file offset.
inline void padToEven(MFile& f, int32_t& fileOfs)
{
    if (fileOfs & 1) {
        f.writeU8(0);
        ++fileOfs;
    }
}

} // namespace med::mmd
