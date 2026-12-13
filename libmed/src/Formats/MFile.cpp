#include "med/MFile.h"

#include "med/Errors.h"
#include "med/Host.h"

#include <algorithm>
#include <cstring>

namespace med {

namespace {

[[noreturn]] void throwFileError(int stringId, const std::string& name)
{
    throw OM_Error_File(loadStr(stringId), name);
}

} // namespace

// 0x462CA0. The body is hidden by Armadillo nanomites. What the port does:
// read mode opens the file for binary reading, write mode creates /
// truncates it (read and write, so that the savers can seek back and patch
// chunk sizes). arg3 / arg4 (memory-write mode? see notes) are accepted
// and ignored: the port always writes straight to the file. A file that
// cannot be opened throws OM_Error_File (228 read, 229 write).
MFile::MFile(const std::string& path, bool write, bool arg3, bool arg4)
    : fileName_(path), write_(write)
{
    (void)arg3;
    (void)arg4;
    if (write)
        file_.open(path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    else
        file_.open(path, std::ios::binary | std::ios::in);
    if (!file_.is_open())
        throwFileError(write ? 229 : 228, fileName_);
}

MFile::MFile(std::vector<uint8_t> data, std::string name)
    : fileName_(std::move(name)), memReadBuf_(std::move(data)), memRead_(true)
{
    memReadPos_ = 0;
    memReadSize_ = int32_t(memReadBuf_.size());
}

// 0x461D30 (hidden by nanomites): closes the file.
MFile::~MFile()
{
    if (file_.is_open())
        file_.close();
}

// 0x461F20
void MFile::write(const void* data, int32_t len)
{
    if (memWriteMode_) {
        // Grows in 64 KB steps, or to the size needed when that is more.
        const uint32_t needed = uint32_t(len) + uint32_t(memWritePos_);
        if (needed > memWriteBuf_.size()) {
            size_t grow = memWriteBuf_.size() + 0x10000;
            if (needed >= grow)
                grow = needed;
            try {
                memWriteBuf_.resize(grow);
            } catch (const std::bad_alloc&) {
                error_ = true;
                throwFileError(232, fileName_);
            }
        }
        std::memcpy(memWriteBuf_.data() + memWritePos_, data, size_t(len));
        memWritePos_ += len;
        if (memWritePos_ > memWriteSize_)
            memWriteSize_ = memWritePos_;
        return;
    }
    file_.clear();
    file_.write(static_cast<const char*>(data), len);
    if (!file_)
        throwFileError(229, fileName_);
}

// 0x462050
void MFile::seek(int32_t pos)
{
    if (memWriteMode_) {
        memWritePos_ = pos;
    } else if (memRead_) {
        memReadPos_ = pos;
    } else {
        file_.clear();
        file_.seekg(pos, std::ios::beg);
        if (!file_)
            throwFileError(230, fileName_);
    }
}

// 0x4620C0
void MFile::skip(int32_t delta)
{
    if (memWriteMode_) {
        memWritePos_ += delta;
    } else if (memRead_) {
        memReadPos_ += delta;
    } else {
        file_.clear();
        file_.seekg(delta, std::ios::cur);
        if (!file_)
            throwFileError(230, fileName_);
    }
}

// 0x462130
void MFile::seekEnd()
{
    if (memWriteMode_) {
        memWritePos_ = memWriteSize_;
    } else if (memRead_) {
        memReadPos_ = memReadSize_;
    } else {
        file_.clear();
        file_.seekg(0, std::ios::end);
        if (!file_)
            throwFileError(230, fileName_);
    }
}

// 0x4621A0
void MFile::writeBE16(uint16_t v)
{
    const uint8_t b[2] = {uint8_t(v >> 8), uint8_t(v)};
    write(b, 2);
}

// 0x4621C0
void MFile::writeBE16s(int16_t v)
{
    writeBE16(uint16_t(v));
}

// 0x4621E0
void MFile::writeU8(uint8_t v)
{
    write(&v, 1);
}

// 0x4621F0: MED's native (x86) order.
void MFile::writeLE16(uint16_t v)
{
    const uint8_t b[2] = {uint8_t(v), uint8_t(v >> 8)};
    write(b, 2);
}

// 0x462200
void MFile::writeLE16s(int16_t v)
{
    writeLE16(uint16_t(v));
}

// 0x462210
void MFile::writeLE32(uint32_t v)
{
    const uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
    write(b, 4);
}

// 0x462220
void MFile::writeLE32s(int32_t v)
{
    writeLE32(uint32_t(v));
}

// 0x462230
void MFile::writeS8(int8_t v)
{
    write(&v, 1);
}

// 0x462240
void MFile::writeString(std::string_view s)
{
    write(s.data(), int32_t(s.size()));
}

// 0x462270
void MFile::writeBE32(uint32_t v)
{
    const uint8_t b[4] = {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
    write(b, 4);
}

// 0x4622A0
int32_t MFile::tell()
{
    if (memWriteMode_)
        return memWritePos_;
    if (memRead_)
        return memReadPos_;
    file_.clear();
    const auto pos = file_.tellg();
    if (pos < 0)
        throwFileError(230, fileName_);
    return int32_t(pos);
}

// 0x462300
int32_t MFile::getSize()
{
    const int32_t pos = tell();
    seekEnd();
    const int32_t size = tell();
    seek(pos);
    return size;
}

// 0x462810. File mode: like mmioRead, a short read is accepted (the rest
// of dst is zeroed here; MED left what was there), only 0 bytes read
// throws OM_EOF, a requested length of 0 included. Memory mode: MED's
// memcpy had no bounds check; the port copies what is there and throws
// OM_EOF when nothing is left.
void MFile::read(void* dst, int32_t len)
{
    if (memRead_) {
        if (len <= 0)
            return;
        const int32_t avail = (memReadPos_ >= 0 && memReadPos_ < memReadSize_) ? memReadSize_ - memReadPos_ : 0;
        if (avail <= 0)
            throw OM_EOF();
        const int32_t n = std::min(len, avail);
        std::memcpy(dst, memReadBuf_.data() + memReadPos_, size_t(n));
        if (n < len)
            std::memset(static_cast<char*>(dst) + n, 0, size_t(len - n));
        memReadPos_ += len;
        return;
    }
    file_.clear();
    if (len < 0)
        throwFileError(228, fileName_);
    file_.read(static_cast<char*>(dst), len);
    const std::streamsize got = file_.gcount();
    if (file_.bad())
        throwFileError(228, fileName_);
    if (got <= 0)
        throw OM_EOF();
    // Unsigned, so the compiler can see the zero fill stays inside dst.
    const size_t have = size_t(got), want = size_t(len);
    if (have < want)
        std::memset(static_cast<char*>(dst) + have, 0, want - have);
}

// 0x464300 / 0x483220 / 0x46BB20. MED raised an invalid-parameter error
// for an empty vector (&v[0]); the port reads nothing then.
void MFile::read(std::vector<char>& v)
{
    if (v.empty())
        return;
    read(v.data(), int32_t(v.size()));
}

// 0x4628B0
void MFile::readBE32(int32_t& out)
{
    uint8_t b[4] = {};
    read(b, 4);
    out = int32_t(uint32_t(b[3]) | (uint32_t(b[2]) << 8) | (uint32_t(b[1]) << 16) | (uint32_t(b[0]) << 24));
}

// 0x4628F0
uint16_t MFile::readBE16()
{
    uint8_t b[2] = {};
    read(b, 2);
    return uint16_t(b[1] | (b[0] << 8));
}

// 0x462910
int16_t MFile::readBE16s()
{
    return int16_t(readBE16());
}

// 0x462930
uint8_t MFile::readU8()
{
    uint8_t b = 0;
    read(&b, 1);
    return b;
}

// 0x462950
int8_t MFile::readS8()
{
    return int8_t(readU8());
}

// 0x462970
uint32_t MFile::readBE32()
{
    uint8_t b[4] = {};
    read(b, 4);
    return uint32_t(b[3]) | (uint32_t(b[2]) << 8) | (uint32_t(b[1]) << 16) | (uint32_t(b[0]) << 24);
}

// 0x4629B0
uint32_t MFile::readLE32()
{
    uint8_t b[4] = {};
    read(b, 4);
    return uint32_t(b[0]) | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
}

// 0x4629D0
int32_t MFile::readLE32s()
{
    return int32_t(readLE32());
}

// 0x4629F0
int16_t MFile::readLE16()
{
    uint8_t b[2] = {};
    read(b, 2);
    return int16_t(b[0] | (b[1] << 8));
}

// 0x462A10
int32_t MFile::readBE32s()
{
    return int32_t(readBE32());
}

// 0x462A50
void MFile::readStruct(void* dst, const char* fmt)
{
    auto* out = static_cast<uint8_t*>(dst);
    for (; *fmt; ++fmt) {
        switch (*fmt) {
        case 'B':
        case 'C':
            *out++ = readU8();
            break;
        case 'W':
        case 'S': {
            const uint16_t v = readBE16();
            std::memcpy(out, &v, 2);
            out += 2;
            break;
        }
        case 'L':
        case 'U': {
            const uint32_t v = readBE32();
            std::memcpy(out, &v, 4);
            out += 4;
            break;
        }
        default:
            break;
        }
    }
}

// 0x462BC0
void MFile::writeStruct(const void* src, const char* fmt)
{
    const auto* in = static_cast<const uint8_t*>(src);
    for (; *fmt; ++fmt) {
        switch (*fmt) {
        case 'B':
        case 'C':
            writeU8(*in++);
            break;
        case 'W':
        case 'S': {
            uint16_t v;
            std::memcpy(&v, in, 2);
            writeBE16(v);
            in += 2;
            break;
        }
        case 'L':
        case 'U': {
            uint32_t v;
            std::memcpy(&v, in, 4);
            writeBE32(v);
            in += 4;
            break;
        }
        default:
            break;
        }
    }
}

} // namespace med
