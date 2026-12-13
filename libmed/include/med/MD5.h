// MD5 (0x4D8CC0..0x4D95C0): the RFC 1321 message digest MED's VST host
// fingerprints plugin DLLs with (computeFileMD5, med/MD5Hash.h). A clean
// RFC 1321 implementation (docs/PORTING.md "Third-party code"); the context
// layout follows MED's (state A..D, 64-bit bit count, 64-byte buffer,
// digest at +128).
#pragma once

#include <cstdint>

namespace med {

class MD5 {
public:
    // 0x4D8CC0: A=0x67452301 B=0xefcdab89 C=0x98badcfe D=0x10325476, count 0.
    MD5();
    // 0x4D95A0 (wraps MD5Update 0x4D9410)
    void update(const uint8_t* data, uint32_t len);
    // 0x4D95C0 (MD5Final 0x4D94C0 into the digest buffer). MED finalised on
    // every call; the port finalises once and returns the same digest after.
    const uint8_t* digest();

private:
    // 0x4D8D30: the compression function over one 64-byte block.
    static void transform(uint32_t state[4], const uint8_t block[64]);
    // 0x4D94C0
    void finalRaw();

    uint32_t state_[4];          // +0
    uint32_t count_[2] = {0, 0}; // +16 bit count, low/high
    uint8_t buffer_[64] = {};    // +24
    uint8_t digest_[16] = {};    // +128
    bool finalized_ = false;
};

}  // namespace med
