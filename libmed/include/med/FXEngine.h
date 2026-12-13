// FXEngine: the refcounted singleton through which MED's core reaches
// plugins (fxengine_ref / fxengine_unref). It collects providers (only the
// VSTPluginProvider), maps plugin names and provider types to them, and
// creates / restores FXPlugins. FXEnginePrototype is the abstract interface
// (vftable B616A4), FXEngine the implementation (B61C9C, 40 bytes).
#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "med/FXPlugin.h"

namespace med {

class FXPluginProvider;
class VSTPluginProvider;

class FXEnginePrototype {
public:
    // 0x4C5140
    FXEnginePrototype() = default;
    FXEnginePrototype(const FXEnginePrototype&) = delete;
    FXEnginePrototype& operator=(const FXEnginePrototype&) = delete;

    virtual std::vector<std::string> effectNames() = 0;                      // +0
    virtual std::vector<std::string> instrumentNames() = 0;                  // +4
    virtual std::vector<std::string> instrumentPaths() = 0;                  // +8
    virtual FXPlugin* createPlugin(const std::string& name) = 0;             // +12 caller owns
    virtual FXPlugin* restorePlugin(const std::vector<char>& state) = 0;     // +16 caller owns
    virtual std::string pluginNameFromState(const std::vector<char>& state) = 0;  // +20
    virtual void showConfig() = 0;                                           // +24 (menu: cmd_fxEngineCommand)
    // +28 0x4C42C0 (dtor), 0x4C42D0 (scalar deleting)
    virtual ~FXEnginePrototype() = default;
};

class FXEngine : public FXEnginePrototype {
public:
    // 0x4D76C0: empty containers, creates the VSTPluginProvider (+32) and
    // registers it (the provider's ctor loads settings and scans).
    FXEngine();
    // 0x4CC030 (dtor), 0x4CF8C0 (scalar deleting): deletes the provider.
    ~FXEngine() override;

    // 0x4D7F10: refreshProviders() if any provider->takeChangedFlag(), then
    // effectNames as a sorted list.
    std::vector<std::string> effectNames() override;
    // 0x4D81B0: same refresh; instrumentNames (provider order, not re-sorted).
    std::vector<std::string> instrumentNames() override;
    // 0x4D83E0: same refresh; instrumentPaths (parallel to instrumentNames).
    std::vector<std::string> instrumentPaths() override;
    // 0x4CF0D0: name in effectNames -> effectProviders[name]->createPlugin,
    // else in instrumentNames -> instrumentProviders[name]->createPlugin;
    // then plugin->setParentWindow(main window). nullptr if unknown.
    FXPlugin* createPlugin(const std::string& name) override;
    // 0x4CF520: reads providerType + pluginName from the blob; requires the
    // type in providersByType and the name in effectProviders or
    // instrumentProviders; createPlugin through that provider,
    // setParentWindow, then plugin->setState(state) (its result ignored:
    // the plugin is returned even if the state did not apply).
    FXPlugin* restorePlugin(const std::vector<char>& state) override;
    // 0x4CF240: second QString of the blob; empty if the blob is empty or
    // either string is empty. (Virtual slot, but uses no member.)
    std::string pluginNameFromState(const std::vector<char>& state) override;
    // 0x4CBFD0: providers.front()->showConfig(main window).
    void showConfig() override;
    // +32 0x4D72C0: adds p once; effectNames |= p->effectNames();
    // instrumentNames = p->instrumentNames(); instrumentPaths =
    // p->instrumentPaths(); providersByType[p->providerType()] = p;
    // effectProviders / instrumentProviders[name] = p for each name.
    virtual void registerProvider(FXPluginProvider* p);

    // 0x4D77C0 ("FXEngine::instance"): create on first use, else ++refcount.
    static FXEngine* addRef();
    // 0x4C4D60: --refcount; deletes the singleton at zero.
    static void release();

private:
    // The refresh step shared by 0x4D7F10 / 0x4D81B0 / 0x4D83E0: clear the
    // name sets and re-register every provider.
    void refreshProviders();

    std::vector<FXPluginProvider*> providers;                                  // +4  QList<FXPluginProvider*>
    std::unordered_map<std::string, FXPluginProvider*> effectProviders;        // +8  QHash<QString,..>
    std::unordered_map<std::string, FXPluginProvider*> instrumentProviders;    // +12
    std::unordered_map<std::string, FXPluginProvider*> providersByType;        // +16
    std::set<std::string> effectNameSet;                                       // +20 QSet<QString> (effectNames() sorts it: qSort)
    std::vector<std::string> instrumentNameList;                               // +24 QStringList
    std::vector<std::string> instrumentPathList;                               // +28 QStringList
    std::unique_ptr<VSTPluginProvider> vstProvider;                            // +32
};

extern FXEngine* g_fxEngine;      // DC9E7C
extern int32_t g_fxEngineRef;     // DC9E80

// 0x4C3AF0: entry the core uses (MixGroupFX ctor, Instrument copy, VSTi
// loading, the app's main). Was also QtBridge::ensureApplication.
FXEngine* fxengine_ref();
// 0x4C3B00: FXEngine::release(); the Qt teardown it also did is dropped.
int32_t fxengine_unref();

// 0x449460: menu command (ui.main): fxengine_ref()->showConfig(); fxengine_unref().
void cmd_fxEngineCommand();

}  // namespace med
