// LZO1X decompression, for OctaMED SoundStudio's compressed modules
// ("OctaMEDCmpr0", see SongLoader). Written for this port from the LZO1X
// stream format (as Linux's Documentation/staging/lzo.rst describes it),
// not from the LZO library; every read and copy is bounds-checked.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace med::lzo1x {

// Decompresses `in` into exactly `outSize` bytes. false on a malformed
// stream (overrun, a distance before the start, no end marker) or a
// different size.
bool decompress(const uint8_t* in, size_t inSize, std::vector<uint8_t>& out, size_t outSize);

} // namespace med::lzo1x
