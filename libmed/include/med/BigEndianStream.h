// BigEndianStream: the QDataStream encodings MED's VST layer wrote, so the
// VST state blobs stored in songs (.vstfx sidecar, VSTi instrument chunks),
// the VSTCache setting and MED's .fxp presets read and write byte for byte.
//
// MED.exe links Qt 4.6.2 and never calls setVersion / setFloatingPointPrecision,
// so every stream is QDataStream::Qt_4_6 (version 12), big-endian, with
// floatingPointPrecision = DoublePrecision. Consequences, all kept here:
//   * `<< float` writes an 8-byte IEEE double, `>> float` reads 8 bytes and
//     narrows (Qt sub_52F110 / sub_52EF20). This applies to VST parameter
//     values in the state blob AND in MED's .fxp files (see VSTPluginProxy.h).
//   * QString: uint32 byte length (0xFFFFFFFF = null QString), UTF-16BE units.
//   * QByteArray: uint32 length (0xFFFFFFFF = null), bytes.
//   * bool: one byte (0/1). QPoint: int32 x, int32 y.
//   * QDateTime (version >= 7): QDate uint32 julianDay, QTime uint32 msecs
//     since midnight (0xFFFFFFFF = null), int8 timeSpec.
//
// std::string carries UTF-8 here; MED converted with toLatin1 / fromAscii,
// so a non-Latin-1 name came out as '?' in MED: the port is a superset.
//
// New code: the Qt addresses in the comments are the inlined/linked Qt
// functions it replaces (not ported).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace med {

// QDateTime as QDataStream (version 12) stores it. Used for
// VSTPluginInfo::fileDate (QFileInfo::lastModified, local time).
struct QtDateTime {
    uint32_t julianDay = 0;          // QDate jd; 0 = null date
    uint32_t msecs = 0xFFFFFFFFu;    // QTime mds; 0xFFFFFFFF = null time
    // Qt 4 streams its private QDateTimePrivate::Spec here, not Qt::TimeSpec:
    // -1 LocalUnknown (what QFileInfo::lastModified gave), 0 LocalStandard,
    // 1 LocalDST, 2 UTC, 3 OffsetFromUTC.
    int8_t spec = -1;
    bool isNull() const { return julianDay == 0 && msecs == 0xFFFFFFFFu; }
    friend bool operator==(const QtDateTime& a, const QtDateTime& b) {
        return a.julianDay == b.julianDay && a.msecs == b.msecs && a.spec == b.spec;
    }
    friend bool operator<(const QtDateTime& a, const QtDateTime& b) {
        return a.julianDay != b.julianDay ? a.julianDay < b.julianDay : a.msecs < b.msecs;
    }
    // Local-time conversion of a file's last-write time (what QFileInfo::lastModified
    // returned on Windows: FILETIME -> SYSTEMTIME -> local, milliseconds kept),
    // spec -1 (LocalUnknown).
    static QtDateTime fromUnixMs(int64_t unixMsUtc);
};

class BigEndianStream {
public:
    enum class Status { Ok, ReadPastEnd, ReadCorruptData };

    // Write mode over an internal buffer (QDataStream(&byteArray, WriteOnly), Qt sub_52ECC0).
    BigEndianStream() = default;
    // Read mode over a copy-free view of bytes (QDataStream(const QByteArray&)).
    BigEndianStream(const void* data, size_t size);
    explicit BigEndianStream(const std::vector<uint8_t>& data) : BigEndianStream(data.data(), data.size()) {}
    explicit BigEndianStream(const std::vector<char>& data) : BigEndianStream(data.data(), data.size()) {}

    bool isReading() const { return in_ != nullptr; }
    const std::vector<uint8_t>& data() const { return out_; }
    std::vector<uint8_t> takeData() { return std::move(out_); }
    size_t pos() const { return pos_; }
    void seek(size_t pos);                       // write mode: may seek back to patch (RttiObject::serialize)
    bool atEnd() const;
    Status status() const { return status_; }
    // QDataStream::resetStatus / setStatus (Qt 4: setStatus only records the
    // first error). MED's QHash readers save, reset and restore the status.
    void resetStatus() { status_ = Status::Ok; }
    void setStatus(Status s) { if (status_ == Status::Ok) status_ = s; }

    // Raw bytes (Qt sub_52E630 writeRawData / sub_52E510 readRawData / sub_52EA20 skipRawData).
    void writeRawData(const void* p, size_t n);
    bool readRawData(void* p, size_t n);         // false and zero-fill on short read
    void skipRawData(size_t n);

    // Integers.
    BigEndianStream& operator<<(int8_t v);
    BigEndianStream& operator<<(uint8_t v);
    BigEndianStream& operator<<(bool v);         // Qt sub_52E610
    BigEndianStream& operator<<(int32_t v);      // Qt sub_52E5B0
    BigEndianStream& operator<<(uint32_t v);
    BigEndianStream& operator<<(int64_t v);
    BigEndianStream& operator<<(uint64_t v);
    BigEndianStream& operator>>(int8_t& v);
    BigEndianStream& operator>>(uint8_t& v);
    BigEndianStream& operator>>(bool& v);
    BigEndianStream& operator>>(int32_t& v);     // Qt sub_52E420
    BigEndianStream& operator>>(uint32_t& v);
    BigEndianStream& operator>>(int64_t& v);
    BigEndianStream& operator>>(uint64_t& v);

    // Floating point, Qt 4.6 DoublePrecision: float travels as an 8-byte double.
    BigEndianStream& operator<<(float v);        // Qt sub_52F110 -> sub_52F1B0
    BigEndianStream& operator<<(double v);       // Qt sub_52F1B0
    BigEndianStream& operator>>(float& v);       // Qt sub_52EF20 (reads 8, narrows)
    BigEndianStream& operator>>(double& v);      // Qt sub_52EFE0
    // A true 4-byte big-endian float, for callers that need the standard layout.
    void writeFloat32(float v);
    bool readFloat32(float& v);

    // QString (Qt sub_50E670 <<). Null QString: writeNullQString / isNull.
    void writeQString(const std::string& utf8);
    void writeNullQString();
    bool readQString(std::string& utf8, bool* isNull = nullptr);

    // QByteArray (Qt sub_5276D0 << / sub_528E90 >>).
    void writeQByteArray(const void* p, size_t n);
    void writeQByteArray(const std::vector<uint8_t>& v) { writeQByteArray(v.data(), v.size()); }
    void writeNullQByteArray();
    bool readQByteArray(std::vector<uint8_t>& v, bool* isNull = nullptr);

    // QPoint (Qt sub_57F010).
    void writeQPoint(int32_t x, int32_t y);
    bool readQPoint(int32_t& x, int32_t& y);

    // QDateTime (version 12 layout above).
    BigEndianStream& operator<<(const QtDateTime& v);
    BigEndianStream& operator>>(QtDateTime& v);

private:
    std::vector<uint8_t> out_;
    const uint8_t* in_ = nullptr;
    size_t inSize_ = 0;
    size_t pos_ = 0;
    Status status_ = Status::Ok;
};

}  // namespace med
