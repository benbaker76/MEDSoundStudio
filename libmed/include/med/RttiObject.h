// RttiObject / TypeUtil<T> / FieldDesc: MED's small reflection system
// (rttiobject.cpp / typeutil.h in the VST layer). A class lists its fields
// in a static null-terminated table {name, nameLen, field, TypeUtil*}; the
// base class serializes them name-tagged and size-prefixed, so a record
// stays readable when fields are added or removed. Used for VSTPluginInfo
// (the VSTCache setting); the RTTI names also appear in the core static
// initializers (0xB5xxxx).
//
// Record encoding (RttiObject::serialize 0x4C46B0 / deserialize 0x4C44E0),
// over BigEndianStream:
//   int32 count (fields passing shouldSave)
//   per field: uint8 nameLen, name bytes (no NUL), then
//     isByteArray() type: QByteArray (fieldToBytes) - no extra size;
//     otherwise: int32 size, payload (TypeUtil::write). When size(v) is -1
//     the size is written as -1, the payload written, then the size is
//     back-patched with (end - start - 4).
//   On read an unknown field name goes to readUnknownField(); if that
//   returns false the int32 size is read and that many bytes skipped
//   (size -1 is taken as 0).
//
// Port decision: FieldDesc keeps MED's order and names but the field is
// reached through an accessor function instead of a byte offset
// (offsetof is not valid on classes with std::string members). The
// original offset stays in the table's comment.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "med/BigEndianStream.h"
#include "med/MD5Hash.h"

namespace med {

class RttiObject;
class TypeUtilBase;

// 16 bytes in MED (TypeUtilFieldDesc, table g_vstPluginInfoFields D5B6F0).
struct FieldDesc {
    const char* name = nullptr;              // +0  nullptr terminates the table
    int32_t nameLen = 0;                     // +4
    void* (*field)(RttiObject* obj) = nullptr;  // +8  was int offsetInObject
    const TypeUtilBase* type = nullptr;      // +12
};

// Abstract value handler (vftable B6193C: slots 0..28 pure, +32 dtor).
class TypeUtilBase {
public:
    // 0x4C69F0
    TypeUtilBase() = default;
    virtual bool isByteArray() const = 0;                                   // +0
    virtual int32_t size(const void* v) const = 0;                          // +4  -1 = unknown, back-patched
    virtual void write(const void* v, BigEndianStream& s) const = 0;        // +8
    virtual void read(void* v, BigEndianStream& s) const = 0;               // +12
    virtual void copy(void* dst, const void* src) const = 0;                // +16
    virtual bool equals(const void* a, const void* b) const = 0;            // +20
    // +24 ("instance" in symbols.json): the nested field table of a value;
    // every leaf type returns a static empty table (e.g. 0x4C7290 -> DCA2A4).
    virtual const FieldDesc* fieldTable(const void* v) const = 0;
    // +28: cached count of fieldTable(v) (0x4C72A0, 0x4C7400, 0x4C7540,
    // 0x4C76A0, 0x4C77B0, 0x4C78C0; one static per type). Unused by MED.
    virtual int32_t fieldCount(const void* v) const = 0;
    // +32 (0x4C6900 / 0x4C6910 base, 0x4C6990..0x4C69E0 per type)
    virtual ~TypeUtilBase() = default;
};

// TypeUtil<T>: one singleton per type. Members are defined in
// src/Util/RttiObject.cpp (or src/Vst/) for the instantiations below only.
//
// | T (MED)              | port T       | ctor     | size()          | write / read            | copy / equals      | instance | dtor     |
// |----------------------|--------------|----------|-----------------|-------------------------|--------------------|----------|----------|
// | QDateTime            | QtDateTime   | 0x4C71D0 | 0x4C71E0 (-1)   | 0x4C7200 / 0x4C7220     | 0x4C7240 / 0x4C7260| 0x4C7290 | 0x4C72E0 |
// | quint64              | uint64_t     | 0x4C7300 | 0x4C7340 (8)    | 0x4C7360 / 0x4C7380     | 0x4C73A0 / 0x4C73C0| 0x4C73F0 | 0x4C7440 |
// | QString              | std::string  | 0x4C7460 | 0x4C7470 (*)    | 0x4C74A0 / 0x4C74C0     | 0x4C74E0 / 0x4C7500| 0x4C7530 | 0x4C7580 |
// | MD5Hash              | MD5Hash      | 0x4C75A0 | 0x4C75D0 (-1)   | 0x4C75F0 / 0x4C7610 raw16| 0x4C7630 / 0x4C7660| 0x4C7690 | 0x4C76E0 |
// | uint                 | uint32_t     | 0x4C7700 | 0x4C7710 (4)    | 0x4C7730 / 0x4C7750     | 0x4C7770 / 0x4C7780| 0x4C77A0 | 0x4C77F0 |
// | bool                 | bool         | 0x4C7810 | 0x4C7820 (-1)   | 0x4C7840 / 0x4C7860     | 0x4C7880 / 0x4C7890| 0x4C78B0 | 0x4C7900 |
//
// (*) QString size is 2*length+6 (length in UTF-16 units) although the
// QDataStream payload is 2*length+4: MED writes that wrong size prefix and
// the port must too (readers of known fields ignore it; skipping an unknown
// QString field overshoots by 2 bytes - a MED bug, kept).
// isByteArray() is false for all six. Static singletons DCA304..DCA32C,
// atexit dtors 0xB56500..0xB56530 (dropped: function-local statics).
template <class T>
class TypeUtil final : public TypeUtilBase {
public:
    TypeUtil() = default;
    bool isByteArray() const override;
    int32_t size(const void* v) const override;
    void write(const void* v, BigEndianStream& s) const override;
    void read(void* v, BigEndianStream& s) const override;
    void copy(void* dst, const void* src) const override;
    bool equals(const void* a, const void* b) const override;
    const FieldDesc* fieldTable(const void* v) const override;
    int32_t fieldCount(const void* v) const override;
    ~TypeUtil() override = default;

    static const TypeUtil& instance();
};

extern template class TypeUtil<QtDateTime>;
extern template class TypeUtil<uint64_t>;
extern template class TypeUtil<std::string>;
extern template class TypeUtil<MD5Hash>;
extern template class TypeUtil<uint32_t>;
extern template class TypeUtil<bool>;

// The other TypeUtil<T>::size stubs in the VST range (returning 4, 8, 20 or 60:
// 0x4C5640, 0x4C5660, 0x4C5780, 0x4C5A90..0x4C5AD0, 0x4C5B20..0x4C5B50,
// 0x4C6430, 0x4C6A30, 0x4C6A40, 0x4C7920, 0x4D1230, 0x4D1320..0x4D1390,
// 0x4D22E0, 0x4D5300) are identical-code-folded sizeof() bodies of Qt/STL
// templates with no TypeUtil vtable: not ported (see analysis/port/vst.md).

// Reflective base (vftable B616C8).
class RttiObject {
public:
    // 0x4C4DB0
    RttiObject() = default;
    // 0x4C5130
    RttiObject(const RttiObject&) = default;
    RttiObject& operator=(const RttiObject&) = default;

    // +0  0x4C4420 (dtor), 0x4C4980 (scalar deleting)
    virtual ~RttiObject() = default;
    // +4  0x4C4460: returns -1 (record version / type id; never overridden in MED)
    virtual int32_t version() const;
    // +8  0x4C4470: true - include this field when serializing
    virtual bool shouldSave(const void* field) const;
    // +12 0x4C4480: false - a stored field this class no longer has
    virtual bool readUnknownField(const char* name, BigEndianStream& in);
    // +16 0x4C4490: null QByteArray - byte-array image of an isByteArray() field
    virtual std::vector<uint8_t> fieldToBytes(const void* field) const;
    // +20 0x4C44C0: no-op (takes the QByteArray by value)
    virtual void fieldFromBytes(void* field, std::vector<uint8_t> bytes);
    // +24 0x4C44E0
    virtual void deserialize(BigEndianStream& in);
    // +28 0x4C46B0
    virtual void serialize(BigEndianStream& out) const;
    // +32 0x4C4950: nullptr
    virtual const FieldDesc* findField(const char* name) const;
    // +36 0x4C4960: static empty table (DC9E8C)
    virtual const FieldDesc* fieldTable() const;
    // +40 0x4C4970: 0
    virtual int32_t fieldCount() const;

    // 0x4C49C0: same field table -> TypeUtil::copy per field; otherwise
    // match src's fields by name (findField) when their TypeUtil is the same.
    void copyFields(const RttiObject& src);
};

}  // namespace med
