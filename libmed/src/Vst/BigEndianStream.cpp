// BigEndianStream: QDataStream (Qt 4.6, version 12, big-endian,
// DoublePrecision) as MED's VST layer used it. New code; the Qt functions it
// stands for are named in med/BigEndianStream.h.
#include "med/BigEndianStream.h"

#include <cstring>
#include <ctime>

namespace med {

namespace {

// UTF-8 -> UTF-16 code units (invalid bytes become U+FFFD).
std::u16string utf8ToUtf16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    size_t i = 0;
    const size_t n = s.size();
    while (i < n) {
        const uint8_t c = uint8_t(s[i]);
        uint32_t cp = 0xFFFD;
        size_t len = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
            cp = (uint32_t(c & 0x1F) << 6) | (uint8_t(s[i + 1]) & 0x3F);
            len = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
            cp = (uint32_t(c & 0x0F) << 12) | (uint32_t(uint8_t(s[i + 1]) & 0x3F) << 6) |
                 (uint8_t(s[i + 2]) & 0x3F);
            len = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
            cp = (uint32_t(c & 0x07) << 18) | (uint32_t(uint8_t(s[i + 1]) & 0x3F) << 12) |
                 (uint32_t(uint8_t(s[i + 2]) & 0x3F) << 6) | (uint8_t(s[i + 3]) & 0x3F);
            len = 4;
        }
        i += len;
        if (cp >= 0x10000 && cp <= 0x10FFFF) {
            cp -= 0x10000;
            out.push_back(char16_t(0xD800 + (cp >> 10)));
            out.push_back(char16_t(0xDC00 + (cp & 0x3FF)));
        } else {
            out.push_back(char16_t(cp > 0x10FFFF ? 0xFFFD : cp));
        }
    }
    return out;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(char(cp));
    } else if (cp < 0x800) {
        out.push_back(char(0xC0 | (cp >> 6)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(char(0xE0 | (cp >> 12)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(char(0xF0 | (cp >> 18)));
        out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    }
}

// Days from 1970-01-01 to y-m-d (proleptic Gregorian).
int64_t daysFromCivil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + int64_t(doe) - 719468;
}

}  // namespace

// QFileInfo::lastModified as Qt 4 built it on Windows: the UTC file time
// converted to local wall-clock time, milliseconds kept, spec LocalUnknown.
QtDateTime QtDateTime::fromUnixMs(int64_t unixMsUtc) {
    int64_t secs = unixMsUtc / 1000;
    int64_t ms = unixMsUtc % 1000;
    if (ms < 0) {
        ms += 1000;
        --secs;
    }
    const std::time_t t = std::time_t(secs);
    std::tm lt{};
#if defined(_WIN32)
    localtime_s(&lt, &t);
#else
    localtime_r(&t, &lt);
#endif
    QtDateTime r;
    // Julian day of 1970-01-01 is 2440588.
    r.julianDay = uint32_t(daysFromCivil(int64_t(lt.tm_year) + 1900, unsigned(lt.tm_mon + 1), unsigned(lt.tm_mday)) +
                           2440588);
    r.msecs = uint32_t(((lt.tm_hour * 60 + lt.tm_min) * 60 + lt.tm_sec) * 1000 + int(ms));
    r.spec = -1;
    return r;
}

BigEndianStream::BigEndianStream(const void* data, size_t size)
    : in_(static_cast<const uint8_t*>(data)), inSize_(size) {
    // A null pointer with size 0 is still a (empty) read stream.
    static const uint8_t kEmpty = 0;
    if (!in_) {
        in_ = &kEmpty;
        inSize_ = 0;
    }
}

void BigEndianStream::seek(size_t pos) {
    if (isReading()) {
        pos_ = pos > inSize_ ? inSize_ : pos;
    } else {
        if (pos > out_.size()) out_.resize(pos, 0);
        pos_ = pos;
    }
}

bool BigEndianStream::atEnd() const {
    return isReading() ? pos_ >= inSize_ : true;
}

void BigEndianStream::writeRawData(const void* p, size_t n) {
    if (isReading() || n == 0) return;
    const uint8_t* b = static_cast<const uint8_t*>(p);
    const size_t end = pos_ + n;
    if (end > out_.size()) out_.resize(end);
    std::memcpy(out_.data() + pos_, b, n);
    pos_ = end;
}

// QIODevice::read semantics: whatever is left is consumed; a short read sets
// ReadPastEnd and the caller's value is zeroed.
bool BigEndianStream::readRawData(void* p, size_t n) {
    uint8_t* b = static_cast<uint8_t*>(p);
    if (!isReading()) {
        if (n) std::memset(b, 0, n);
        setStatus(Status::ReadPastEnd);
        return false;
    }
    const size_t avail = inSize_ - pos_;
    if (avail < n) {
        if (n) std::memset(b, 0, n);
        pos_ = inSize_;
        setStatus(Status::ReadPastEnd);
        return false;
    }
    if (n) std::memcpy(b, in_ + pos_, n);
    pos_ += n;
    return true;
}

void BigEndianStream::skipRawData(size_t n) {
    if (!isReading()) return;
    const size_t avail = inSize_ - pos_;
    if (avail < n) {
        pos_ = inSize_;
        setStatus(Status::ReadPastEnd);
        return;
    }
    pos_ += n;
}

// ---- integers -------------------------------------------------------------

namespace {
template <class U>
void putBE(BigEndianStream& s, U v) {
    uint8_t b[sizeof(U)];
    for (size_t i = 0; i < sizeof(U); ++i) b[i] = uint8_t(v >> (8 * (sizeof(U) - 1 - i)));
    s.writeRawData(b, sizeof(U));
}
template <class U>
U getBE(BigEndianStream& s) {
    uint8_t b[sizeof(U)];
    s.readRawData(b, sizeof(U));
    U v = 0;
    for (size_t i = 0; i < sizeof(U); ++i) v = U((v << 8) | b[i]);
    return v;
}
}  // namespace

BigEndianStream& BigEndianStream::operator<<(int8_t v) { putBE<uint8_t>(*this, uint8_t(v)); return *this; }
BigEndianStream& BigEndianStream::operator<<(uint8_t v) { putBE<uint8_t>(*this, v); return *this; }
BigEndianStream& BigEndianStream::operator<<(bool v) { putBE<uint8_t>(*this, v ? 1 : 0); return *this; }
BigEndianStream& BigEndianStream::operator<<(int32_t v) { putBE<uint32_t>(*this, uint32_t(v)); return *this; }
BigEndianStream& BigEndianStream::operator<<(uint32_t v) { putBE<uint32_t>(*this, v); return *this; }
BigEndianStream& BigEndianStream::operator<<(int64_t v) { putBE<uint64_t>(*this, uint64_t(v)); return *this; }
BigEndianStream& BigEndianStream::operator<<(uint64_t v) { putBE<uint64_t>(*this, v); return *this; }

BigEndianStream& BigEndianStream::operator>>(int8_t& v) { v = int8_t(getBE<uint8_t>(*this)); return *this; }
BigEndianStream& BigEndianStream::operator>>(uint8_t& v) { v = getBE<uint8_t>(*this); return *this; }
// Qt 4 reads a qint8 and takes any non-zero value as true.
BigEndianStream& BigEndianStream::operator>>(bool& v) { v = getBE<uint8_t>(*this) != 0; return *this; }
BigEndianStream& BigEndianStream::operator>>(int32_t& v) { v = int32_t(getBE<uint32_t>(*this)); return *this; }
BigEndianStream& BigEndianStream::operator>>(uint32_t& v) { v = getBE<uint32_t>(*this); return *this; }
BigEndianStream& BigEndianStream::operator>>(int64_t& v) { v = int64_t(getBE<uint64_t>(*this)); return *this; }
BigEndianStream& BigEndianStream::operator>>(uint64_t& v) { v = getBE<uint64_t>(*this); return *this; }

// ---- floating point (Qt 4.6 DoublePrecision) --------------------------------

BigEndianStream& BigEndianStream::operator<<(float v) { return *this << double(v); }

BigEndianStream& BigEndianStream::operator<<(double v) {
    uint64_t bits;
    std::memcpy(&bits, &v, 8);
    putBE<uint64_t>(*this, bits);
    return *this;
}

BigEndianStream& BigEndianStream::operator>>(float& v) {
    double d = 0.0;
    *this >> d;
    v = float(d);
    return *this;
}

BigEndianStream& BigEndianStream::operator>>(double& v) {
    const uint64_t bits = getBE<uint64_t>(*this);
    std::memcpy(&v, &bits, 8);
    return *this;
}

void BigEndianStream::writeFloat32(float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    putBE<uint32_t>(*this, bits);
}

bool BigEndianStream::readFloat32(float& v) {
    const uint32_t bits = getBE<uint32_t>(*this);
    std::memcpy(&v, &bits, 4);
    return status_ == Status::Ok;
}

// ---- QString ----------------------------------------------------------------

void BigEndianStream::writeQString(const std::string& utf8) {
    const std::u16string u = utf8ToUtf16(utf8);
    *this << uint32_t(u.size() * 2);
    for (char16_t c : u) putBE<uint16_t>(*this, uint16_t(c));
}

void BigEndianStream::writeNullQString() { *this << uint32_t(0xFFFFFFFFu); }

bool BigEndianStream::readQString(std::string& utf8, bool* isNull) {
    utf8.clear();
    if (isNull) *isNull = false;
    uint32_t bytes = 0;
    *this >> bytes;
    if (status_ != Status::Ok) return false;
    if (bytes == 0xFFFFFFFFu) {
        if (isNull) *isNull = true;
        return true;
    }
    if (bytes & 1) {
        setStatus(Status::ReadCorruptData);
        return false;
    }
    const size_t units = bytes / 2;
    std::u16string u;
    u.reserve(units);
    for (size_t i = 0; i < units; ++i) {
        const uint16_t c = getBE<uint16_t>(*this);
        if (status_ != Status::Ok) {
            utf8.clear();
            return false;
        }
        u.push_back(char16_t(c));
    }
    for (size_t i = 0; i < u.size(); ++i) {
        uint32_t cp = u[i];
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < u.size() && u[i + 1] >= 0xDC00 && u[i + 1] < 0xE000) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (uint32_t(u[i + 1]) - 0xDC00);
            ++i;
        } else if (cp >= 0xD800 && cp < 0xE000) {
            cp = 0xFFFD;
        }
        appendUtf8(utf8, cp);
    }
    return true;
}

// ---- QByteArray -------------------------------------------------------------

void BigEndianStream::writeQByteArray(const void* p, size_t n) {
    *this << uint32_t(n);
    writeRawData(p, n);
}

void BigEndianStream::writeNullQByteArray() { *this << uint32_t(0xFFFFFFFFu); }

bool BigEndianStream::readQByteArray(std::vector<uint8_t>& v, bool* isNull) {
    v.clear();
    if (isNull) *isNull = false;
    uint32_t len = 0;
    *this >> len;
    if (status_ != Status::Ok) return false;
    if (len == 0xFFFFFFFFu) {
        if (isNull) *isNull = true;
        return true;
    }
    const size_t avail = isReading() ? inSize_ - pos_ : 0;
    if (len > avail) {
        // Qt reads what is there and reports ReadPastEnd; the array is cleared.
        pos_ = isReading() ? inSize_ : pos_;
        setStatus(Status::ReadPastEnd);
        return false;
    }
    v.resize(len);
    return readRawData(v.data(), len);
}

// ---- QPoint / QDateTime -----------------------------------------------------

void BigEndianStream::writeQPoint(int32_t x, int32_t y) {
    *this << x << y;
}

bool BigEndianStream::readQPoint(int32_t& x, int32_t& y) {
    *this >> x >> y;
    return status_ == Status::Ok;
}

BigEndianStream& BigEndianStream::operator<<(const QtDateTime& v) {
    return *this << v.julianDay << v.msecs << v.spec;
}

BigEndianStream& BigEndianStream::operator>>(QtDateTime& v) {
    return *this >> v.julianDay >> v.msecs >> v.spec;
}

}  // namespace med
