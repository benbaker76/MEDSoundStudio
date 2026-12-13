// FXPluginProvider: a source of plugins for the FXEngine (vftable at
// 0x4C50F0's FXPluginProvider; only implementation VSTPluginProvider).
// Slots +0..+32 are this interface; VSTPluginProvider adds +36..+60.
#pragma once

#include <string>
#include <vector>

namespace med {

class FXPlugin;

class FXPluginProvider {
public:
    // 0x4C50F0
    FXPluginProvider() = default;
    FXPluginProvider(const FXPluginProvider&) = delete;
    FXPluginProvider& operator=(const FXPluginProvider&) = delete;

    // +0 0x4C4290: default false. True once after the plugin list changed
    // (FXEngine then rebuilds its name lists).
    virtual bool takeChangedFlag();
    virtual std::string providerType() const = 0;                // +4  "VST": first QString of a state blob
    virtual std::string displayName() const = 0;                 // +8  "VST Plugins"
    virtual void showConfig(void* parentWindow) = 0;             // +12 plugin-folder dialog (UI thread)
    virtual std::vector<std::string> effectNames() = 0;          // +16
    virtual std::vector<std::string> instrumentNames() = 0;      // +20
    virtual std::vector<std::string> instrumentPaths() = 0;      // +24
    virtual FXPlugin* createPlugin(const std::string& name) = 0; // +28 nullptr on failure; caller owns
    // +32 0x4C4280 (dtor), 0x4C42A0 (scalar deleting)
    virtual ~FXPluginProvider() = default;
};

}  // namespace med
