// MmdChunkTable: an MMD tag list with "used" flags (0x46C060..0x46C600).
#include "Formats/MmdChunkTable.h"

#include "Formats/MmdUtil.h"
#include "med/BinaryIO.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MmdFormat.h"

namespace med {

// 0x46C600. Leaves the file after the last value (before the zero tag).
MmdChunkTable::MmdChunkTable(MFile& f)
    : file_(&f)
{
    const int32_t start = f.tell();
    count_ = 0;
    while (f.readBE32()) {
        ++count_;
        f.readBE32();
    }
    f.seek(start);
    pairs_ = readU32Table(f, unsigned(2 * count_));
    used_.assign(size_t(count_), 0);
}

// 0x46C060
bool MmdChunkTable::markUsed(uint32_t tag)
{
    for (int32_t i = 0; i < count_; ++i) {
        if (pairs_.at(size_t(2 * i)) == tag) {
            used_[size_t(i)] = 1;
            return true;
        }
    }
    return false;
}

// 0x46C0C0
uint32_t MmdChunkTable::getOffset(uint32_t tag)
{
    return getOffsetOr(tag, 0);
}

// 0x46C130
uint32_t MmdChunkTable::getOffsetOr(uint32_t tag, uint32_t defaultValue)
{
    for (int32_t i = 0; i < count_; ++i) {
        if (pairs_.at(size_t(2 * i)) == tag) {
            used_[size_t(i)] = 1;
            return pairs_.at(size_t(2 * i + 1));
        }
    }
    return defaultValue;
}

// 0x46C1B0
void MmdChunkTable::seekTo(uint32_t tag)
{
    for (int32_t i = 0; i < count_; ++i) {
        if (pairs_.at(size_t(2 * i)) == tag) {
            used_[size_t(i)] = 1;
            file_->seek(int32_t(pairs_.at(size_t(2 * i + 1))));
            return;
        }
    }
}

// 0x46C230
void MmdChunkTable::checkUnused(std::vector<std::string>& warnings) const
{
    for (int32_t i = 0; i < count_; ++i) {
        if (used_[size_t(i)])
            continue;
        const uint32_t tag = pairs_.at(size_t(2 * i));
        if (tag & kMmdTagMustKnow)
            throw OM_Error_Misc(loadStr(242));
        if (tag & kMmdTagMustWarn)
            mmd::addUnique(warnings, loadStr(243));
    }
}

} // namespace med
