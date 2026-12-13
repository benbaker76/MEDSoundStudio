// RttiObject / TypeUtil<T>: MED's name-tagged field serialization
// (rttiobject.cpp / typeutil.h of the VST layer). The record layout is
// described in med/RttiObject.h.
#include "med/RttiObject.h"

#include <cstring>

namespace med {

namespace {

// QString::size() of a UTF-8 std::string: UTF-16 code units.
int32_t utf16Length(const std::string& s) {
    int32_t n = 0;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        if (c < 0x80) {
            i += 1;
            n += 1;
        } else if ((c & 0xE0) == 0xC0) {
            i += 2;
            n += 1;
        } else if ((c & 0xF0) == 0xE0) {
            i += 3;
            n += 1;
        } else if ((c & 0xF8) == 0xF0) {
            i += 4;
            n += 2;  // surrogate pair
        } else {
            i += 1;
            n += 1;
        }
    }
    return n;
}

// The static empty table every leaf TypeUtil returns (0x4C7290 -> DCA2A4 ...)
// and RttiObject::fieldTable's DC9E8C.
const FieldDesc kEmptyFieldTable[1] = {};

int32_t countFields(const FieldDesc* t) {
    int32_t n = 0;
    if (t)
        while (t[n].name) ++n;
    return n;
}

}  // namespace

// ---- RttiObject defaults (util-classified stubs 0x4C4460..0x4C4970) ---------

// 0x4C4460
int32_t RttiObject::version() const { return -1; }

// 0x4C4470
bool RttiObject::shouldSave(const void* /*field*/) const { return true; }

// 0x4C4480
bool RttiObject::readUnknownField(const char* /*name*/, BigEndianStream& /*in*/) { return false; }

// 0x4C4490: a null QByteArray (the port has no null/empty distinction: empty
// means null, which is what serialize tests).
std::vector<uint8_t> RttiObject::fieldToBytes(const void* /*field*/) const { return {}; }

// 0x4C44C0
void RttiObject::fieldFromBytes(void* /*field*/, std::vector<uint8_t> /*bytes*/) {}

// 0x4C4950
const FieldDesc* RttiObject::findField(const char* /*name*/) const { return nullptr; }

// 0x4C4960
const FieldDesc* RttiObject::fieldTable() const { return kEmptyFieldTable; }

// 0x4C4970
int32_t RttiObject::fieldCount() const { return 0; }

// 0x4C44E0
void RttiObject::deserialize(BigEndianStream& in) {
    int32_t count = 0;
    in >> count;
    for (int32_t i = 0; i < count; ++i) {
        uint8_t nameLen = 0;
        char name[260];
        in.readRawData(&nameLen, 1);
        in.readRawData(name, nameLen);
        name[nameLen] = 0;
        const FieldDesc* f = findField(name);
        if (f) {
            if (f->type->isByteArray()) {
                std::vector<uint8_t> bytes;
                in.readQByteArray(bytes);
                fieldFromBytes(f->field(this), bytes);
            } else {
                // The size prefix of a known field is read and ignored.
                int32_t size = 0;
                in >> size;
                f->type->read(f->field(this), in);
            }
        } else if (!readUnknownField(name, in)) {
            int32_t size = 0;
            in >> size;
            if (size == -1) size = 0;
            // MED passed any other value to QDataStream::skipRawData; a
            // negative one would have seeked backwards. Only positive sizes
            // skip here.
            else if (size > 0)
                in.skipRawData(size_t(size));
        }
    }
}

// 0x4C46B0
void RttiObject::serialize(BigEndianStream& out) const {
    RttiObject* self = const_cast<RttiObject*>(this);

    int32_t count = 0;
    for (const FieldDesc* f = fieldTable(); f->name; ++f) {
        void* field = f->field(self);
        if (!shouldSave(field)) continue;
        if (!f->type->isByteArray() || !fieldToBytes(field).empty()) ++count;
    }

    out << count;
    for (const FieldDesc* f = fieldTable(); f->name; ++f) {
        void* field = f->field(self);
        if (!shouldSave(field)) continue;
        const uint8_t nameLen = uint8_t(f->nameLen);
        if (f->type->isByteArray()) {
            const std::vector<uint8_t> bytes = fieldToBytes(field);
            if (!bytes.empty()) {
                out.writeRawData(&nameLen, 1);
                out.writeRawData(f->name, nameLen);
                out.writeQByteArray(bytes);
            }
            continue;
        }
        out.writeRawData(&nameLen, 1);
        out.writeRawData(f->name, nameLen);
        const int32_t size = f->type->size(field);
        if (size == -1) {
            // Unknown size: write -1, the payload, then back-patch the
            // prefix with the payload length.
            const size_t start = out.pos();
            out << int32_t(-1);
            f->type->write(field, out);
            const size_t end = out.pos();
            out.seek(start);
            out << int32_t(end - start - 4);
            out.seek(end);
        } else {
            out << size;
            f->type->write(field, out);
        }
    }
}

// 0x4C49C0
void RttiObject::copyFields(const RttiObject& src) {
    RttiObject& s = const_cast<RttiObject&>(src);
    if (s.fieldTable() == fieldTable()) {
        for (const FieldDesc* f = fieldTable(); f->name; ++f) f->type->copy(f->field(this), f->field(&s));
        return;
    }
    for (const FieldDesc* sf = s.fieldTable(); sf->name; ++sf) {
        const FieldDesc* f = findField(sf->name);
        // MED dereferenced the result unchecked (a field src has and this
        // class lacks crashed); the port skips it.
        if (f && f->type == sf->type) f->type->copy(f->field(this), sf->field(&s));
    }
}

// ---- TypeUtil<T> ----------------------------------------------------------
//
// The six instantiations differ only in size / write / read; the per-type
// bodies are the overloads below, each with the address of the TypeUtil<T>
// virtual it stands for. copy / equals are T's operator= / operator== with
// the same-pointer shortcut MED had; ctors, dtors and isByteArray (false
// for all six) are the template's.
//
// | T          | size     | write    | read     | copy     | equals   | fieldTable | fieldCount |
// | QDateTime  | 0x4C71E0 | 0x4C7200 | 0x4C7220 | 0x4C7240 | 0x4C7260 | 0x4C7290   | 0x4C72A0   |
// | quint64    | 0x4C7340 | 0x4C7360 | 0x4C7380 | 0x4C73A0 | 0x4C73C0 | 0x4C73F0   | 0x4C7400   |
// | QString    | 0x4C7470 | 0x4C74A0 | 0x4C74C0 | 0x4C74E0 | 0x4C7500 | 0x4C7530   | 0x4C7540   |
// | MD5Hash    | 0x4C75D0 | 0x4C75F0 | 0x4C7610 | 0x4C7630 | 0x4C7660 | 0x4C7690   | 0x4C76A0   |
// | uint       | 0x4C7710 | 0x4C7730 | 0x4C7750 | 0x4C7770 | 0x4C7780 | 0x4C77A0   | 0x4C77B0   |
// | bool       | 0x4C7820 | 0x4C7840 | 0x4C7860 | 0x4C7880 | 0x4C7890 | 0x4C78B0   | 0x4C78C0   |
// isByteArray: 0x4C71F0, 0x4C7350, 0x4C7490, 0x4C75E0, 0x4C7720, 0x4C7830.
// ctors: 0x4C71D0, 0x4C7300, 0x4C7460, 0x4C75A0, 0x4C7700, 0x4C7810.

namespace {

// 0x4C71E0
int32_t typeSize(const QtDateTime*) { return -1; }
// 0x4C7200
void typeWrite(const QtDateTime& v, BigEndianStream& s) { s << v; }
// 0x4C7220
void typeRead(QtDateTime& v, BigEndianStream& s) { s >> v; }

// 0x4C7340
int32_t typeSize(const uint64_t*) { return 8; }
// 0x4C7360
void typeWrite(const uint64_t& v, BigEndianStream& s) { s << v; }
// 0x4C7380
void typeRead(uint64_t& v, BigEndianStream& s) { s >> v; }

// 0x4C7470: 2 * length + 6, although the stream payload is 2 * length + 4
// (MED bug, kept: VSTCache records carry this prefix). MED's null check is
// on the field pointer, never null in practice.
int32_t typeSize(const std::string* v) { return v ? 2 * utf16Length(*v) + 6 : -1; }
// 0x4C74A0
void typeWrite(const std::string& v, BigEndianStream& s) { s.writeQString(v); }
// 0x4C74C0
void typeRead(std::string& v, BigEndianStream& s) { s.readQString(v); }

// 0x4C75D0
int32_t typeSize(const MD5Hash*) { return -1; }
// 0x4C75F0: 16 raw bytes.
void typeWrite(const MD5Hash& v, BigEndianStream& s) { s.writeRawData(v.digest, 16); }
// 0x4C7610
void typeRead(MD5Hash& v, BigEndianStream& s) { s.readRawData(v.digest, 16); }

// 0x4C7710
int32_t typeSize(const uint32_t*) { return 4; }
// 0x4C7730: written as qint32.
void typeWrite(const uint32_t& v, BigEndianStream& s) { s << int32_t(v); }
// 0x4C7750
void typeRead(uint32_t& v, BigEndianStream& s) {
    int32_t x = 0;
    s >> x;
    v = uint32_t(x);
}

// 0x4C7820
int32_t typeSize(const bool*) { return -1; }
// 0x4C7840
void typeWrite(const bool& v, BigEndianStream& s) { s << v; }
// 0x4C7860
void typeRead(bool& v, BigEndianStream& s) { s >> v; }

}  // namespace

template <class T>
bool TypeUtil<T>::isByteArray() const {
    return false;
}

template <class T>
int32_t TypeUtil<T>::size(const void* v) const {
    return typeSize(static_cast<const T*>(v));
}

template <class T>
void TypeUtil<T>::write(const void* v, BigEndianStream& s) const {
    typeWrite(*static_cast<const T*>(v), s);
}

template <class T>
void TypeUtil<T>::read(void* v, BigEndianStream& s) const {
    typeRead(*static_cast<T*>(v), s);
}

template <class T>
void TypeUtil<T>::copy(void* dst, const void* src) const {
    *static_cast<T*>(dst) = *static_cast<const T*>(src);
}

template <class T>
bool TypeUtil<T>::equals(const void* a, const void* b) const {
    return a == b || *static_cast<const T*>(a) == *static_cast<const T*>(b);
}

// A leaf type's nested field table: the static empty one.
template <class T>
const FieldDesc* TypeUtil<T>::fieldTable(const void*) const {
    return kEmptyFieldTable;
}

// Counted once per type (MED's statics D5B638, D5B658, D5B680, D5B6A8,
// D5B6C8, D5B6E8).
template <class T>
int32_t TypeUtil<T>::fieldCount(const void* v) const {
    static const int32_t n = countFields(fieldTable(v));
    return n;
}

// The singletons DCA304..DCA32C.
template <class T>
const TypeUtil<T>& TypeUtil<T>::instance() {
    static const TypeUtil<T> s;
    return s;
}

template class TypeUtil<QtDateTime>;
template class TypeUtil<uint64_t>;
template class TypeUtil<std::string>;
template class TypeUtil<MD5Hash>;
template class TypeUtil<uint32_t>;
template class TypeUtil<bool>;

}  // namespace med
