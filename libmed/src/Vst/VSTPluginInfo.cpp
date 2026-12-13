// VSTPluginInfo: the VSTCache record of one plugin DLL, and the QHash
// stream operators of the two caches.
#include "med/VSTPluginInfo.h"

#include <cstring>

namespace med {

namespace {

template <class T, T VSTPluginInfo::*M>
void* fieldOf(RttiObject* o) {
    return &(static_cast<VSTPluginInfo*>(o)->*M);
}

}  // namespace

// 0x4C9000: g_vstPluginInfoFields (D5B6F0), built on first use in MED. The
// order is the on-disk order of every VSTCache record.
const FieldDesc* VSTPluginInfo::fieldTable() const {
    static const FieldDesc kFields[] = {
        {"fileDate", 8, &fieldOf<QtDateTime, &VSTPluginInfo::fileDate>, &TypeUtil<QtDateTime>::instance()},     // +4
        {"fileSize", 8, &fieldOf<uint64_t, &VSTPluginInfo::fileSize>, &TypeUtil<uint64_t>::instance()},         // +8
        {"fileName", 8, &fieldOf<std::string, &VSTPluginInfo::fileName>, &TypeUtil<std::string>::instance()},   // +20
        {"fileMD5", 7, &fieldOf<MD5Hash, &VSTPluginInfo::fileMD5>, &TypeUtil<MD5Hash>::instance()},             // +28
        {"pluginName", 10, &fieldOf<std::string, &VSTPluginInfo::pluginName>, &TypeUtil<std::string>::instance()},  // +24
        {"pluginTag", 9, &fieldOf<uint32_t, &VSTPluginInfo::pluginTag>, &TypeUtil<uint32_t>::instance()},       // +16
        {"isSynth", 7, &fieldOf<bool, &VSTPluginInfo::isSynth>, &TypeUtil<bool>::instance()},                   // +45
        {"disabled", 8, &fieldOf<bool, &VSTPluginInfo::disabled>, &TypeUtil<bool>::instance()},                 // +44
        {nullptr, 0, nullptr, nullptr},
    };
    return kFields;
}

// 0x4C6930: counted once (g_VSTPluginInfo_fieldCount D5B5F4).
int32_t VSTPluginInfo::fieldCount() const {
    static const int32_t n = [this] {
        int32_t c = 0;
        for (const FieldDesc* f = fieldTable(); f->name; ++f) ++c;
        return c;
    }();
    return n;
}

// 0x4CE320: MED built a QHash<QByteArray, const FieldDesc*> once
// (g_VSTPluginInfo_fieldHash DCA33C); eight entries, so a linear search
// gives the same answers.
const FieldDesc* VSTPluginInfo::findField(const char* name) const {
    for (const FieldDesc* f = fieldTable(); f->name; ++f)
        if (std::strcmp(f->name, name) == 0) return f;
    return nullptr;
}

// 0x4D29B0: Qt 4 writes count, then (key, value) walking from end() back to
// begin(); the order is not significant on read.
BigEndianStream& operator<<(BigEndianStream& s, const VstCacheByPath& h) {
    s << uint32_t(h.size());
    for (const auto& [key, info] : h) {
        s.writeQString(key);
        info.serialize(s);
    }
    return s;
}

// 0x4D2A20
BigEndianStream& operator<<(BigEndianStream& s, const VstCacheByMd5& h) {
    s << uint32_t(h.size());
    for (const auto& [key, info] : h) {
        s.writeRawData(key.digest, 16);
        info.serialize(s);
    }
    return s;
}

// 0x4CDFD0: Qt 4's QHash reader: saves and resets the stream status, clears,
// reads count entries while the status is Ok (insertMulti: the last record
// of a key wins here), clears on error, restores an earlier error.
BigEndianStream& operator>>(BigEndianStream& s, VstCacheByPath& h) {
    const BigEndianStream::Status oldStatus = s.status();
    s.resetStatus();
    h.clear();
    uint32_t n = 0;
    s >> n;
    for (uint32_t i = 0; i < n; ++i) {
        if (s.status() != BigEndianStream::Status::Ok) break;
        std::string key;
        VSTPluginInfo info;
        s.readQString(key);
        info.deserialize(s);
        h[key] = info;
    }
    if (s.status() != BigEndianStream::Status::Ok) h.clear();
    if (oldStatus != BigEndianStream::Status::Ok) s.setStatus(oldStatus);
    return s;
}

// 0x4CE130
BigEndianStream& operator>>(BigEndianStream& s, VstCacheByMd5& h) {
    const BigEndianStream::Status oldStatus = s.status();
    s.resetStatus();
    h.clear();
    uint32_t n = 0;
    s >> n;
    for (uint32_t i = 0; i < n; ++i) {
        if (s.status() != BigEndianStream::Status::Ok) break;
        MD5Hash key;
        VSTPluginInfo info;
        s.readRawData(key.digest, 16);
        info.deserialize(s);
        h[key] = info;
    }
    if (s.status() != BigEndianStream::Status::Ok) h.clear();
    if (oldStatus != BigEndianStream::Status::Ok) s.setStatus(oldStatus);
    return s;
}

}  // namespace med
