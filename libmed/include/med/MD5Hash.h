// MD5Hash: the 16-byte digest MED's VST host fingerprints plugin DLLs with
// (VSTPluginProvider cache key, VSTPluginInfo::fileMD5). The MD5 engine
// itself (MD5 0x4D8CC0..0x4D95C0) is util's: med/MD5.h.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace med {

struct MD5Hash {
    uint8_t digest[16] = {};   // +0

    MD5Hash() = default;
    // 0x4C4A70
    MD5Hash(const MD5Hash& o) = default;
    // 0x4C4A90
    MD5Hash& operator=(const MD5Hash& o) = default;
    // 0x4C4AB0
    bool operator==(const MD5Hash& o) const { return std::memcmp(digest, o.digest, 16) == 0; }
    bool operator!=(const MD5Hash& o) const { return !(*this == o); }
};

// qHash(MD5Hash) (QHash<MD5Hash,..>::findNode 0x4C7E20) = first dword, little-endian.
struct MD5HashHasher {
    size_t operator()(const MD5Hash& h) const {
        return size_t(uint32_t(h.digest[0]) | uint32_t(h.digest[1]) << 8 | uint32_t(h.digest[2]) << 16 |
                      uint32_t(h.digest[3]) << 24);
    }
};

// 0x4C6B10: MD5 of a whole file, read in 64 KB chunks. If the file cannot be
// opened MED returns the digest of no data (d41d8cd9...), not zeros.
MD5Hash computeFileMD5(const std::string& path);

}  // namespace med
