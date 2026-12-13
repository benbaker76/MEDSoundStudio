// An MMD tag list ({uint32 tag; uint32 value} pairs ended by a zero tag:
// after MMD0exp, and the per-track / per-mix-group info lists), with a
// "used" flag per tag so that checkUnused can complain about tags nobody
// understood (kMmdTagMustKnow / kMmdTagMustWarn, med/MmdFormat.h).
// MmdChunkTable, 16 bytes in MED.exe. Private to io.mmd.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace med {

class MFile;   // io.formats (med/MFile.h)

class MmdChunkTable {
public:
    // 0x46C600: counts the pairs up to the zero tag, seeks back and reads
    // them (readU32Table); all unused.
    explicit MmdChunkTable(MFile& f);
    // 0x46C350
    ~MmdChunkTable() = default;

    MmdChunkTable(const MmdChunkTable&) = delete;
    MmdChunkTable& operator=(const MmdChunkTable&) = delete;

    // 0x46C060: true if `tag` is present; marks it used.
    bool markUsed(uint32_t tag);
    // 0x46C0C0: the tag's value, 0 if absent; marks it used.
    uint32_t getOffset(uint32_t tag);
    // 0x46C130: the tag's value, `defaultValue` if absent; marks it used.
    uint32_t getOffsetOr(uint32_t tag, uint32_t defaultValue);
    // 0x46C1B0: seeks the file to the tag's value (an offset); marks it
    // used. Does nothing if absent.
    void seekTo(uint32_t tag);
    // 0x46C230: for every unused tag: kMmdTagMustKnow throws
    // OM_Error_Misc(string 242); kMmdTagMustWarn adds string 243 to
    // `warnings` (if not already there).
    void checkUnused(std::vector<std::string>& warnings) const;

    int count() const { return count_; }

private:
    MFile* file_ = nullptr;                    // +0
    std::vector<uint32_t> pairs_;              // +4 (owned vector* in MED) tag, value, tag, value ...
    int32_t count_ = 0;                        // +8 pairs
    std::vector<uint8_t> used_;                // +12 (new bool[count]) one per pair
};

} // namespace med
