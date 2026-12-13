#include "Formats/Lzo1x.h"

namespace med::lzo1x {

namespace {

struct Reader {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    unsigned byte()
    {
        if (p >= end) {
            ok = false;
            return 0;
        }
        return *p++;
    }
    // A length field that was 0: zero bytes count 255 each, then a byte.
    size_t extension(size_t base)
    {
        size_t n = base;
        for (;;) {
            const unsigned b = byte();
            if (!ok)
                return 0;
            if (b)
                return n + b;
            n += 255;
            if (n > (size_t(1) << 30)) {   // nonsense
                ok = false;
                return 0;
            }
        }
    }
};

} // namespace

bool decompress(const uint8_t* in, size_t inSize, std::vector<uint8_t>& out, size_t outSize)
{
    out.clear();
    out.reserve(outSize);
    Reader r{in, in + inSize};

    auto literals = [&](size_t n) {
        if (size_t(r.end - r.p) < n || out.size() + n > outSize)
            return false;
        out.insert(out.end(), r.p, r.p + n);
        r.p += n;
        return true;
    };
    auto match = [&](size_t dist, size_t len) {
        if (dist == 0 || dist > out.size() || out.size() + len > outSize)
            return false;
        size_t from = out.size() - dist;
        for (size_t i = 0; i < len; ++i)   // may overlap what it writes
            out.push_back(out[from + i]);
        return true;
    };

    // `state`: literals copied by the last instruction (0..3, or 4 for a
    // run of 4 or more), which decides what instructions 0..15 mean.
    int state = 0;
    unsigned op = r.byte();
    if (!r.ok)
        return false;
    if (op >= 18) {   // the first byte: a literal run of op - 17
        const size_t n = op - 17;
        if (!literals(n))
            return false;
        state = n >= 4 ? 4 : int(n);
        op = r.byte();
    } else if (op == 17) {
        return false;   // LZO-RLE, not LZO1X
    }

    for (;;) {
        if (!r.ok)
            return false;
        size_t trailing = 0;   // the literals after a match (S S)
        if (op < 16) {
            if (state == 0) {
                // 0000LLLL: a literal run of 3 + L (L 0: 18 + extension)
                const size_t n = op ? 3 + op : r.extension(15) + 3;
                if (!r.ok || !literals(n))
                    return false;
                state = 4;
                op = r.byte();
                continue;
            }
            // 0000DDSS HHHHHHHH: after 1..3 literals a 2-byte match at
            // (H << 2) + D + 1; after 4+ a 3-byte match at that + 2048
            const unsigned h = r.byte();
            const size_t dist = (size_t(h) << 2) + ((op >> 2) & 3) + 1 + (state == 4 ? 2048 : 0);
            if (!r.ok || !match(dist, state == 4 ? 3 : 2))
                return false;
            trailing = op & 3;
        } else if (op < 32) {
            // 0001HLLL [ext] DDDDDDSS DDDDDDDD: length 2 + L (L 0: 9 + ext),
            // distance 16384 + (H << 14) + D; distance 16384 ends the stream
            const size_t len = (op & 7) ? 2 + (op & 7) : r.extension(7) + 2;
            const unsigned lo = r.byte(), hi = r.byte();
            if (!r.ok)
                return false;
            const size_t d = (size_t(hi) << 6) | (lo >> 2);
            const size_t dist = 16384 + (size_t((op >> 3) & 1) << 14) + d;
            if (dist == 16384)
                return out.size() == outSize;   // the end marker
            if (!match(dist, len))
                return false;
            trailing = lo & 3;
        } else if (op < 64) {
            // 001LLLLL [ext] DDDDDDSS DDDDDDDD: length 2 + L (L 0: 33 + ext),
            // distance D + 1
            const size_t len = (op & 31) ? 2 + (op & 31) : r.extension(31) + 2;
            const unsigned lo = r.byte(), hi = r.byte();
            if (!r.ok)
                return false;
            const size_t dist = ((size_t(hi) << 6) | (lo >> 2)) + 1;
            if (!match(dist, len))
                return false;
            trailing = lo & 3;
        } else {
            // 01LDDDSS / 1LLDDDSS HHHHHHHH: length 3 + L (1 bit) or 5 + L
            // (2 bits), distance (H << 3) + D + 1
            const unsigned h = r.byte();
            if (!r.ok)
                return false;
            const size_t len = op >= 128 ? 5 + ((op >> 5) & 3) : 3 + ((op >> 5) & 1);
            const size_t dist = (size_t(h) << 3) + ((op >> 2) & 7) + 1;
            if (!match(dist, len))
                return false;
            trailing = op & 3;
        }
        if (!literals(trailing))
            return false;
        state = int(trailing);
        op = r.byte();
    }
}

} // namespace med::lzo1x
