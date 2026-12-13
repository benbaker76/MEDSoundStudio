// FXEngine: the refcounted singleton MED's core reaches plugins through
// (fxengine.cpp in MED), plus the FXPluginProvider default and the menu
// command.
#include "med/FXEngine.h"

#include "med/BigEndianStream.h"
#include "med/FXPluginProvider.h"
#include "med/VSTPluginProvider.h"
#include "med/VstUi.h"

#include <algorithm>
#include <mutex>

namespace med {

FXEngine* g_fxEngine = nullptr;   // DC9E7C
int32_t g_fxEngineRef = 0;        // DC9E80

namespace {

// New: MED created / released the engine from the UI thread only.
std::mutex& engineRefLock() {
    static std::mutex m;
    return m;
}

// The two QStrings that start every state blob (provider type, plugin
// name). MED built a QByteArray from &state[0] (an empty vector tripped the
// debug STL); the port reports "no names".
bool readStateNames(const std::vector<char>& state, std::string& type, std::string& name) {
    if (state.empty()) return false;
    BigEndianStream s(state);
    s.readQString(type);
    s.readQString(name);
    return true;
}

}  // namespace

// 0x4C4290: shared "return false" stub.
bool FXPluginProvider::takeChangedFlag() { return false; }

// 0x4D76C0
FXEngine::FXEngine() {
    vstProvider = std::make_unique<VSTPluginProvider>();
    registerProvider(vstProvider.get());
}

// 0x4CC030: deletes the provider (MED then flushed posted Qt events and
// dropped its Qt reference).
FXEngine::~FXEngine() { vstProvider.reset(); }

// 0x4D72C0
void FXEngine::registerProvider(FXPluginProvider* p) {
    if (!p) return;
    if (std::find(providers.begin(), providers.end(), p) == providers.end()) providers.push_back(p);
    const std::vector<std::string> effects = p->effectNames();
    const std::vector<std::string> instruments = p->instrumentNames();
    const std::vector<std::string> paths = p->instrumentPaths();
    effectNameSet.insert(effects.begin(), effects.end());
    // Assigned, not merged: the last provider's instruments win (MED had one).
    instrumentNameList = instruments;
    instrumentPathList = paths;
    providersByType[p->providerType()] = p;
    for (const std::string& n : effects) effectProviders[n] = p;
    for (const std::string& n : instruments) instrumentProviders[n] = p;
}

// Shared by 0x4D7F10 / 0x4D81B0 / 0x4D83E0: every provider's flag is taken
// (no short cut); on a change the name lists are rebuilt. The name ->
// provider hashes are not cleared (MED kept stale entries too).
void FXEngine::refreshProviders() {
    bool any = false;
    for (FXPluginProvider* p : providers)
        if (p->takeChangedFlag()) any = true;
    if (!any) return;
    effectNameSet.clear();
    instrumentNameList.clear();
    instrumentPathList.clear();
    const std::vector<FXPluginProvider*> copy = providers;
    for (FXPluginProvider* p : copy) registerProvider(p);
}

// 0x4D7F10: QSet::toList + qSort.
std::vector<std::string> FXEngine::effectNames() {
    refreshProviders();
    return std::vector<std::string>(effectNameSet.begin(), effectNameSet.end());
}

// 0x4D81B0
std::vector<std::string> FXEngine::instrumentNames() {
    refreshProviders();
    return instrumentNameList;
}

// 0x4D83E0
std::vector<std::string> FXEngine::instrumentPaths() {
    refreshProviders();
    return instrumentPathList;
}

// 0x4CF0D0
FXPlugin* FXEngine::createPlugin(const std::string& name) {
    void* mainWindow = vstUi().mainWindow();
    FXPluginProvider* provider = nullptr;
    if (effectNameSet.count(name)) {
        auto it = effectProviders.find(name);
        provider = it != effectProviders.end() ? it->second : nullptr;
    } else if (std::find(instrumentNameList.begin(), instrumentNameList.end(), name) != instrumentNameList.end()) {
        auto it = instrumentProviders.find(name);
        provider = it != instrumentProviders.end() ? it->second : nullptr;
    } else {
        return nullptr;
    }
    // (MED's QHash::operator[] would have handed a null provider to a call;
    // the name sets and hashes are filled together, so that never happened.)
    if (!provider) return nullptr;
    FXPlugin* plugin = provider->createPlugin(name);
    if (plugin) plugin->setParentWindow(mainWindow);
    return plugin;
}

// 0x4CF520
FXPlugin* FXEngine::restorePlugin(const std::vector<char>& state) {
    void* mainWindow = vstUi().mainWindow();
    std::string type, name;
    if (!readStateNames(state, type, name)) return nullptr;
    if (type.empty() || name.empty()) return nullptr;
    auto prov = providersByType.find(type);
    if (prov == providersByType.end()) return nullptr;
    if (!effectProviders.count(name) && !instrumentProviders.count(name)) return nullptr;
    FXPlugin* plugin = prov->second->createPlugin(name);
    if (!plugin) return nullptr;
    plugin->setParentWindow(mainWindow);
    // The result is ignored: the plugin comes back even if its state did not apply.
    plugin->setState(state);
    return plugin;
}

// 0x4CF240
std::string FXEngine::pluginNameFromState(const std::vector<char>& state) {
    std::string type, name;
    if (!readStateNames(state, type, name)) return {};
    if (type.empty() || name.empty()) return {};
    return name;
}

// 0x4CBFD0: the first provider's folder dialog, parented to the active window.
void FXEngine::showConfig() {
    if (providers.empty()) return;
    providers.front()->showConfig(vstUi().mainWindow());
}

// 0x4D77C0
FXEngine* FXEngine::addRef() {
    std::lock_guard<std::mutex> lock(engineRefLock());
    if (g_fxEngine) {
        ++g_fxEngineRef;
    } else {
        g_fxEngine = new FXEngine();
        g_fxEngineRef = 1;
    }
    return g_fxEngine;
}

// 0x4C4D60
void FXEngine::release() {
    FXEngine* doomed = nullptr;
    {
        std::lock_guard<std::mutex> lock(engineRefLock());
        if (--g_fxEngineRef == 0 && g_fxEngine) {
            doomed = g_fxEngine;
            g_fxEngine = nullptr;
        }
    }
    delete doomed;
}

// 0x4C3AF0: QtBridge::ensureApplication (Qt bootstrap) dropped.
FXEngine* fxengine_ref() { return FXEngine::addRef(); }

// 0x4C3B00: FXEngine::release. MED also counted its Qt references and at
// zero unhooked the message hook, released the engine a second time and
// deleted the QApplication; it returned that count (1 after teardown). The
// port returns the engine's remaining reference count.
int32_t fxengine_unref() {
    FXEngine::release();
    std::lock_guard<std::mutex> lock(engineRefLock());
    return g_fxEngineRef;
}

// 0x449460
void cmd_fxEngineCommand() {
    FXEngine* e = fxengine_ref();
    e->showConfig();
    fxengine_unref();
}

}  // namespace med
