// VSTPluginInfo: what the VST scanner knows about one plugin DLL; an
// RttiObject so the VSTCache setting is name-tagged (vftable B6190C,
// 48 bytes in MED).
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "med/BigEndianStream.h"
#include "med/MD5Hash.h"
#include "med/RttiObject.h"

namespace med {

class VSTPluginInfo : public RttiObject {
public:
    // 0x4C6800
    VSTPluginInfo() = default;
    // 0x4C6FA0
    VSTPluginInfo(const VSTPluginInfo& o) = default;
    VSTPluginInfo& operator=(const VSTPluginInfo& o) = default;
    // 0x4C4DC0 (dtor), 0x4C6AF0 (scalar deleting)
    ~VSTPluginInfo() override = default;

    // +32 0x4CE320: name -> FieldDesc through a static hash built once from
    // fieldTable() (g_VSTPluginInfo_fieldHash DCA33C); nullptr if absent.
    const FieldDesc* findField(const char* name) const override;
    // +36 0x4C9000: the static table g_vstPluginInfoFields (D5B6F0), in this
    // order (= on-disk order of the VSTCache records):
    //   "fileDate"   QDateTime  +4
    //   "fileSize"   quint64    +8
    //   "fileName"   QString    +20
    //   "fileMD5"    MD5Hash    +28
    //   "pluginName" QString    +24
    //   "pluginTag"  uint       +16
    //   "isSynth"    bool       +45
    //   "disabled"   bool       +44
    const FieldDesc* fieldTable() const override;
    // +40 0x4C6930: counted once into g_VSTPluginInfo_fieldCount (D5B5F4) -> 8
    int32_t fieldCount() const override;

    QtDateTime fileDate;           // +4  QFileInfo::lastModified of the DLL
    uint64_t fileSize = 0;         // +8
    uint32_t pluginTag = 0;        // +16 AEffect::uniqueID, or 'VSLW' (0x56534C57) for a workspaceVST export
    std::string fileName;          // +20 absolute DLL path (QFileInfo::absoluteFilePath, '/' separators)
    std::string pluginName;        // +24 QFileInfo::completeBaseName: the name the song refers to
    MD5Hash fileMD5;               // +28
    bool disabled = false;         // +44 true until a probe finished (crash blacklisting), or not usable
    bool isSynth = false;          // +45 flags & effFlagsIsSynth (or workspaceVST)
};

// The two VSTCache hashes. MED used QHash::insertMulti on load; keys are
// unique in practice, so a map keeps the last one.
using VstCacheByPath = std::unordered_map<std::string, VSTPluginInfo>;          // key: lower-case DLL path
using VstCacheByMd5 = std::unordered_map<MD5Hash, VSTPluginInfo, MD5HashHasher>;

// QDataStream QHash<K,V> encoding: uint32 count, then count x (key, record).
// MED wrote in reverse bucket order; order is not significant on read.
// 0x4D29B0: key as QString.
BigEndianStream& operator<<(BigEndianStream& s, const VstCacheByPath& h);
// 0x4D2A20: key as 16 raw bytes.
BigEndianStream& operator<<(BigEndianStream& s, const VstCacheByMd5& h);
// 0x4CDFD0: clears, reads; clears again on stream error.
BigEndianStream& operator>>(BigEndianStream& s, VstCacheByPath& h);
// 0x4CE130
BigEndianStream& operator>>(BigEndianStream& s, VstCacheByMd5& h);

}  // namespace med
