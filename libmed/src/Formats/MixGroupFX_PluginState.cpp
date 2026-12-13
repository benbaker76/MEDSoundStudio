// MixGroupFX::addPluginFromState (0x46C490). symbols.json files it as
// "PluginHost::addInstance" under vst, but its `this` is a MixGroupFX
// (fxEngine +4, pluginLock +102520, the slot vectors +102544..+102640);
// neither vst nor core.mixer ported it, and its callers are the .vstfx
// readers (SongLoader::loadSongFile, VstFxSidecar::apply), so it lives here.
#include "med/MixGroupFX.h"

#include "med/FXEngine.h"
#include "med/FXPlugin.h"

namespace med {

// 0x46C490: returns the new slot, or -1 when the engine could not restore
// the plugin.
int32_t MixGroupFX::addPluginFromState(const std::vector<char>& state)
{
    // MED called through the engine pointer unchecked.
    if (!fxEngine)
        return -1;
    FXPlugin* plugin = fxEngine->restorePlugin(state);
    if (!plugin)
        return -1;
    std::lock_guard<std::recursive_mutex> lock(pluginLock);
    slotSampleRate.push_back(0);
    slotResumed.push_back(0);
    slotInitialised.push_back(0);
    slotBlockSize.push_back(0);
    plugins.emplace_back(plugin);
    return int32_t(plugins.size()) - 1;
}

} // namespace med
