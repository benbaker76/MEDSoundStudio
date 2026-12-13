// MD5 (RFC 1321) and computeFileMD5. The MD5 functions were classified
// util in symbols.json; util left them to the vst module (class_owner: MD5
// is vst's), so they live here.
#include "med/MD5.h"
#include "med/MD5Hash.h"
#include "Vst/VstPaths.h"

#include <cstring>
#include <fstream>
#include <filesystem>
#include <vector>

namespace med {

namespace {

inline uint32_t rotl(uint32_t x, int c) { return (x << c) | (x >> (32 - c)); }

inline uint32_t F(uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (~x & z); }
inline uint32_t G(uint32_t x, uint32_t y, uint32_t z) { return (x & z) | (y & ~z); }
inline uint32_t H(uint32_t x, uint32_t y, uint32_t z) { return x ^ y ^ z; }
inline uint32_t I(uint32_t x, uint32_t y, uint32_t z) { return y ^ (x | ~z); }

#define MD5_STEP(f, a, b, c, d, x, s, ac) \
    do {                                  \
        (a) += f((b), (c), (d)) + (x) + uint32_t(ac); \
        (a) = rotl((a), (s));             \
        (a) += (b);                       \
    } while (0)

void encode(uint8_t* out, const uint32_t* in, size_t len) {
    for (size_t i = 0, j = 0; j < len; ++i, j += 4) {
        out[j] = uint8_t(in[i]);
        out[j + 1] = uint8_t(in[i] >> 8);
        out[j + 2] = uint8_t(in[i] >> 16);
        out[j + 3] = uint8_t(in[i] >> 24);
    }
}

}  // namespace

// 0x4D8CC0
MD5::MD5() {
    state_[0] = 0x67452301u;
    state_[1] = 0xefcdab89u;
    state_[2] = 0x98badcfeu;
    state_[3] = 0x10325476u;
}

// 0x4D8D30
void MD5::transform(uint32_t state[4], const uint8_t block[64]) {
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t x[16];
    for (int i = 0; i < 16; ++i)
        x[i] = uint32_t(block[i * 4]) | uint32_t(block[i * 4 + 1]) << 8 | uint32_t(block[i * 4 + 2]) << 16 |
               uint32_t(block[i * 4 + 3]) << 24;

    MD5_STEP(F, a, b, c, d, x[0], 7, 0xd76aa478); MD5_STEP(F, d, a, b, c, x[1], 12, 0xe8c7b756);
    MD5_STEP(F, c, d, a, b, x[2], 17, 0x242070db); MD5_STEP(F, b, c, d, a, x[3], 22, 0xc1bdceee);
    MD5_STEP(F, a, b, c, d, x[4], 7, 0xf57c0faf); MD5_STEP(F, d, a, b, c, x[5], 12, 0x4787c62a);
    MD5_STEP(F, c, d, a, b, x[6], 17, 0xa8304613); MD5_STEP(F, b, c, d, a, x[7], 22, 0xfd469501);
    MD5_STEP(F, a, b, c, d, x[8], 7, 0x698098d8); MD5_STEP(F, d, a, b, c, x[9], 12, 0x8b44f7af);
    MD5_STEP(F, c, d, a, b, x[10], 17, 0xffff5bb1); MD5_STEP(F, b, c, d, a, x[11], 22, 0x895cd7be);
    MD5_STEP(F, a, b, c, d, x[12], 7, 0x6b901122); MD5_STEP(F, d, a, b, c, x[13], 12, 0xfd987193);
    MD5_STEP(F, c, d, a, b, x[14], 17, 0xa679438e); MD5_STEP(F, b, c, d, a, x[15], 22, 0x49b40821);

    MD5_STEP(G, a, b, c, d, x[1], 5, 0xf61e2562); MD5_STEP(G, d, a, b, c, x[6], 9, 0xc040b340);
    MD5_STEP(G, c, d, a, b, x[11], 14, 0x265e5a51); MD5_STEP(G, b, c, d, a, x[0], 20, 0xe9b6c7aa);
    MD5_STEP(G, a, b, c, d, x[5], 5, 0xd62f105d); MD5_STEP(G, d, a, b, c, x[10], 9, 0x02441453);
    MD5_STEP(G, c, d, a, b, x[15], 14, 0xd8a1e681); MD5_STEP(G, b, c, d, a, x[4], 20, 0xe7d3fbc8);
    MD5_STEP(G, a, b, c, d, x[9], 5, 0x21e1cde6); MD5_STEP(G, d, a, b, c, x[14], 9, 0xc33707d6);
    MD5_STEP(G, c, d, a, b, x[3], 14, 0xf4d50d87); MD5_STEP(G, b, c, d, a, x[8], 20, 0x455a14ed);
    MD5_STEP(G, a, b, c, d, x[13], 5, 0xa9e3e905); MD5_STEP(G, d, a, b, c, x[2], 9, 0xfcefa3f8);
    MD5_STEP(G, c, d, a, b, x[7], 14, 0x676f02d9); MD5_STEP(G, b, c, d, a, x[12], 20, 0x8d2a4c8a);

    MD5_STEP(H, a, b, c, d, x[5], 4, 0xfffa3942); MD5_STEP(H, d, a, b, c, x[8], 11, 0x8771f681);
    MD5_STEP(H, c, d, a, b, x[11], 16, 0x6d9d6122); MD5_STEP(H, b, c, d, a, x[14], 23, 0xfde5380c);
    MD5_STEP(H, a, b, c, d, x[1], 4, 0xa4beea44); MD5_STEP(H, d, a, b, c, x[4], 11, 0x4bdecfa9);
    MD5_STEP(H, c, d, a, b, x[7], 16, 0xf6bb4b60); MD5_STEP(H, b, c, d, a, x[10], 23, 0xbebfbc70);
    MD5_STEP(H, a, b, c, d, x[13], 4, 0x289b7ec6); MD5_STEP(H, d, a, b, c, x[0], 11, 0xeaa127fa);
    MD5_STEP(H, c, d, a, b, x[3], 16, 0xd4ef3085); MD5_STEP(H, b, c, d, a, x[6], 23, 0x04881d05);
    MD5_STEP(H, a, b, c, d, x[9], 4, 0xd9d4d039); MD5_STEP(H, d, a, b, c, x[12], 11, 0xe6db99e5);
    MD5_STEP(H, c, d, a, b, x[15], 16, 0x1fa27cf8); MD5_STEP(H, b, c, d, a, x[2], 23, 0xc4ac5665);

    MD5_STEP(I, a, b, c, d, x[0], 6, 0xf4292244); MD5_STEP(I, d, a, b, c, x[7], 10, 0x432aff97);
    MD5_STEP(I, c, d, a, b, x[14], 15, 0xab9423a7); MD5_STEP(I, b, c, d, a, x[5], 21, 0xfc93a039);
    MD5_STEP(I, a, b, c, d, x[12], 6, 0x655b59c3); MD5_STEP(I, d, a, b, c, x[3], 10, 0x8f0ccc92);
    MD5_STEP(I, c, d, a, b, x[10], 15, 0xffeff47d); MD5_STEP(I, b, c, d, a, x[1], 21, 0x85845dd1);
    MD5_STEP(I, a, b, c, d, x[8], 6, 0x6fa87e4f); MD5_STEP(I, d, a, b, c, x[15], 10, 0xfe2ce6e0);
    MD5_STEP(I, c, d, a, b, x[6], 15, 0xa3014314); MD5_STEP(I, b, c, d, a, x[13], 21, 0x4e0811a1);
    MD5_STEP(I, a, b, c, d, x[4], 6, 0xf7537e82); MD5_STEP(I, d, a, b, c, x[11], 10, 0xbd3af235);
    MD5_STEP(I, c, d, a, b, x[2], 15, 0x2ad7d2bb); MD5_STEP(I, b, c, d, a, x[9], 21, 0xeb86d391);

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

#undef MD5_STEP

// 0x4D95A0 / 0x4D9410
void MD5::update(const uint8_t* data, uint32_t len) {
    uint32_t index = (count_[0] >> 3) & 0x3F;
    if ((count_[0] += len << 3) < (len << 3)) ++count_[1];
    count_[1] += len >> 29;
    const uint32_t partLen = 64 - index;
    uint32_t i = 0;
    if (len >= partLen) {
        std::memcpy(&buffer_[index], data, partLen);
        transform(state_, buffer_);
        for (i = partLen; i + 63 < len; i += 64) transform(state_, data + i);
        index = 0;
    }
    if (len > i) std::memcpy(&buffer_[index], data + i, len - i);
}

// 0x4D94C0
void MD5::finalRaw() {
    static const uint8_t kPadding[64] = {0x80};
    uint8_t bits[8];
    encode(bits, count_, 8);
    const uint32_t index = (count_[0] >> 3) & 0x3F;
    const uint32_t padLen = index < 56 ? 56 - index : 120 - index;
    update(kPadding, padLen);
    update(bits, 8);
    encode(digest_, state_, 16);
    // MED wiped the context here (MD5Final); the port keeps the digest only.
    std::memset(buffer_, 0, sizeof(buffer_));
}

// 0x4D95C0
const uint8_t* MD5::digest() {
    if (!finalized_) {
        finalRaw();
        finalized_ = true;
    }
    return digest_;
}

// 0x4C6B10: QFile read in 64 KB chunks. If the file cannot be opened MED
// still returns the digest of no data (d41d8cd98f00b204e9800998ecf8427e).
MD5Hash computeFileMD5(const std::string& path) {
    MD5 md5;
    std::ifstream f(vstpath::fromUtf8(path), std::ios::binary);
    if (f) {
        std::vector<char> buf(0x10000);
        for (;;) {
            f.read(buf.data(), std::streamsize(buf.size()));
            const std::streamsize got = f.gcount();
            if (got <= 0) break;
            md5.update(reinterpret_cast<const uint8_t*>(buf.data()), uint32_t(got));
        }
    }
    MD5Hash h;
    std::memcpy(h.digest, md5.digest(), 16);
    return h;
}

}  // namespace med
