// The <song>.vstfx sidecar: the mix groups' VST effect plugin states.
// Writer: the tail of MmdSaver::saveMMD3 (0x4A08F0); reader: the tail of
// SongLoader::loadSongFile (0x46ED40). No MED addresses of their own.
#include "med/VstFxSidecar.h"

#include "med/Errors.h"
#include "med/FXPlugin.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MixGroup.h"
#include "med/MixGroupFX.h"
#include "med/Song.h"

#include <mutex>

namespace med {

std::string VstFxSidecar::pathFor(const std::string& songPath)
{
    return songPath + ".vstfx";
}

bool VstFxSidecar::hasChunks() const
{
    if (anyPlugins)
        return true;
    for (const Group& g : groups) {
        if (!g.empty())
            return true;
    }
    return false;
}

// Part of 0x4A08F0: per saved sub-song, per mix group, the state of every
// plugin of the group's chain, taken under the chain's lock.
VstFxSidecar VstFxSidecar::collect(Song& song, bool allSubSongs)
{
    VstFxSidecar out;
    const size_t numModules = allSubSongs ? song.subSongs.size() : 1;
    for (size_t m = 0; m < numModules; ++m) {
        SubSong* ss = allSubSongs ? song.subSongs[m].get() : song.curSubSong;
        if (!ss || !ss->mixGroups)
            continue;
        for (const auto& grp : ss->mixGroups->groups) {
            Group chunks;
            if (grp && grp->fx) {
                MixGroupFX& fx = *grp->fx;
                std::lock_guard<std::recursive_mutex> lock(fx.pluginLock);
                if (!fx.plugins.empty()) {
                    for (const auto& p : fx.plugins) {
                        if (p)
                            chunks.push_back(p->getState());   // vf +60
                    }
                    out.anyPlugins = true;
                }
            }
            out.groups.push_back(std::move(chunks));
        }
    }
    return out;
}

// Part of 0x4A08F0
void VstFxSidecar::write(MFile& f) const
{
    f.writeBE32(kIdVstx);
    for (const Group& g : groups) {
        f.writeBE32(kIdFxgr);
        for (const Chunk& c : g) {
            f.writeBE32(kIdData);
            f.writeBE32(uint32_t(c.size()));
            // MED wrote through &c[0] (an abort for an empty chunk).
            if (!c.empty())
                f.write(c.data(), int32_t(c.size()));
        }
    }
    f.writeBE32(kIdEndf);
}

// Part of 0x46ED40: 'VSTX', then, if the next id is 'FXGR', groups
// separated by 'FXGR' up to 'ENDF'. Unknown ids are skipped (MED's switch
// had no default).
void VstFxSidecar::read(MFile& f, const std::string& fileName)
{
    groups.clear();
    anyPlugins = false;
    if (f.readBE32() != kIdVstx)
        throw OM_Error_File(loadStr(239), fileName);
    if (f.readBE32() != kIdFxgr)
        return;
    groups.emplace_back();
    for (;;) {
        const uint32_t id = f.readBE32();
        if (id == kIdEndf)
            return;
        if (id == kIdFxgr) {
            groups.emplace_back();
        } else if (id == kIdData) {
            const uint32_t len = f.readBE32();
            Chunk c(len);
            if (len)
                f.read(c);
            groups.back().push_back(std::move(c));
        }
    }
}

// Part of 0x46ED40: group by group over the song's sub-songs, each chunk
// restored into that group's chain (0x46C490).
void VstFxSidecar::apply(Song& song) const
{
    size_t index = 0;
    for (const auto& ss : song.subSongs) {
        if (!ss->mixGroups)
            continue;
        for (const auto& grp : ss->mixGroups->groups) {
            if (index >= groups.size())
                return;
            if (grp && grp->fx) {
                for (const Chunk& c : groups[index])
                    grp->fx->addPluginFromState(c);
            }
            ++index;
        }
    }
}

} // namespace med
