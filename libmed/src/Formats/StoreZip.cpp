#include "med/StoreZip.h"

#include "med/Errors.h"

#include <array>

namespace med {

namespace {

constexpr uint64_t kMaxSize = 0xFFFFFFFFu;

uint32_t crc32(uint32_t crc, const char* data, size_t n)
{
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < n; ++i)
        crc = table[(crc ^ uint8_t(data[i])) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

} // namespace

StoreZip::StoreZip(const std::filesystem::path& path)
    : path_(path.string()), out_(path, std::ios::binary | std::ios::trunc)
{
    check();
}

void StoreZip::check() const
{
    if (!out_ || pos_ > kMaxSize)
        throw OM_Error_File("Cannot write file %s", path_);
}

void StoreZip::put16(uint32_t v)
{
    const char b[2] = {char(v), char(v >> 8)};
    out_.write(b, 2);
    pos_ += 2;
}

void StoreZip::put32(uint32_t v)
{
    put16(v & 0xFFFF);
    put16(v >> 16);
}

void StoreZip::putEntry(const Entry& e)
{
    put16(20);       // version needed: 2.0
    put16(0);        // flags
    put16(0);        // stored
    put16(0);        // time 00:00
    put16(0x21);     // date 1980-01-01
    put32(e.crc);
    put32(e.size);   // compressed
    put32(e.size);
    put16(uint32_t(e.name.size()));
    put16(0);        // extra field
}

void StoreZip::add(const std::filesystem::path& file, const std::string& name)
{
    std::ifstream in(file, std::ios::binary);
    std::vector<char> buf(1 << 16);
    Entry e{name, 0, 0, uint32_t(pos_)};
    uint64_t size = 0;
    auto read = [&] {
        in.read(buf.data(), std::streamsize(buf.size()));
        return size_t(in.gcount());
    };
    // twice: the header, which comes first, has the checksum
    while (const size_t n = read()) {
        e.crc = crc32(e.crc, buf.data(), n);
        size += n;
    }
    if (!in.eof() || size > kMaxSize)
        throw OM_Error_File("Cannot read file %s", file.string());
    e.size = uint32_t(size);
    put32(0x04034B50);
    putEntry(e);
    out_.write(name.data(), std::streamsize(name.size()));
    in.clear();
    in.seekg(0);
    while (const size_t n = read())
        out_.write(buf.data(), std::streamsize(n));
    pos_ += name.size() + size;
    check();
    entries_.push_back(e);
}

void StoreZip::finish()
{
    const uint64_t dir = pos_;
    for (const Entry& e : entries_) {
        put32(0x02014B50);
        put16(20);   // made by: 2.0, DOS
        putEntry(e);
        put16(0);    // comment
        put16(0);    // disk
        put16(0);    // internal attributes
        put32(0);    // external attributes
        put32(e.offset);
        out_.write(e.name.data(), std::streamsize(e.name.size()));
        pos_ += e.name.size();
    }
    const uint64_t dirSize = pos_ - dir;
    put32(0x06054B50);
    put16(0);
    put16(0);
    put16(uint32_t(entries_.size()));
    put16(uint32_t(entries_.size()));
    put32(uint32_t(dirSize));
    put32(uint32_t(dir));
    put16(0);
    out_.close();
    check();
}

} // namespace med
