// VSTPluginProvider: plugin folders, scanning and the VSTCache, and the
// VstConfig dialog's callbacks (vstpluginprovider.cpp in MED).
#include "med/VSTPluginProvider.h"

#include "Vst/VSTPlugin.h"
#include "Vst/VstHost.h"
#include "Vst/VstPaths.h"
#include "med/Host.h"
#include "med/MEDRegistryKey.h"
#include "med/VstUi.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace med {

namespace fs = std::filesystem;

namespace {

// MED's QSettings at +8: organization "RBF Software", no application name.
// With Qt's native format on Windows that is this key; the port keeps it in
// io.config's RegistryStore under the same path.
const char kVstSettingsKey[] = "HKEY_CURRENT_USER/Software/RBF Software/OrganizationDefaults";

// The plugin file suffix scanFolder looks for (MED: "dll", compared
// lower-case). Elsewhere the VST 2 binaries are shared objects, on macOS
// bundles (Name.vst/, vstpath::binaryOf).
#if defined(_WIN32)
const char kPluginSuffix[] = "dll";
#elif defined(__APPLE__)
const char kPluginSuffix[] = "vst";
#else
const char kPluginSuffix[] = "so";
#endif

std::vector<std::string> settingStringList(const char* name) {
    std::vector<std::string> out;
    MEDRegistryKey k(kVstSettingsKey);
    if (k.isOpen() && k.queryValue(name)) {
        if (k.getValueType() == RegValueClass::MultiString)
            k.getMultiString(out);
        else if (k.getValueType() == RegValueClass::String)
            out.push_back(k.getString());
    }
    return out;
}

int32_t settingInt(const char* name) {
    MEDRegistryKey k(kVstSettingsKey);
    if (k.isOpen() && k.queryValue(name) && k.getValueType() == RegValueClass::Dword) return int32_t(k.getDword());
    return 0;
}

std::string settingString(const char* name) {
    MEDRegistryKey k(kVstSettingsKey);
    if (!k.isOpen()) return {};
    return k.getString(name);
}

std::vector<uint8_t> settingBytes(const char* name) {
    RegistryStore& rs = RegistryStore::instance();
    std::lock_guard<std::recursive_mutex> lock(rs.mutex());
    const RegValue* v = rs.value(kVstSettingsKey, name);
    return v ? v->data : std::vector<uint8_t>{};
}

void setSettingStringList(const char* name, const std::vector<std::string>& v) {
    MEDRegistryKey k(kVstSettingsKey);
    k.create();
    k.setMultiString(name, v);
}

void setSettingInt(const char* name, int32_t v) {
    MEDRegistryKey k(kVstSettingsKey);
    k.create();
    k.setDword(name, uint32_t(v));
}

void setSettingString(const char* name, const std::string& v) {
    MEDRegistryKey k(kVstSettingsKey);
    k.create();
    k.setString(name, v);
}

void setSettingBytes(const char* name, std::vector<uint8_t> bytes) {
    RegistryStore& rs = RegistryStore::instance();
    std::lock_guard<std::recursive_mutex> lock(rs.mutex());
    rs.createKey(kVstSettingsKey);
    RegValue v;
    v.type = RegType::Binary;
    v.data = std::move(bytes);
    rs.setValue(kVstSettingsKey, name, std::move(v));
}

// QSettings::sync: written at once.
void syncSettings() {
    RegistryStore& rs = RegistryStore::instance();
    if (!rs.file().empty()) rs.save();
}

// QFileInfo::size / lastModified (0 and a null date for a missing file).
uint64_t fileSize(const fs::path& p) {
    std::error_code ec;
    const auto n = fs::file_size(vstpath::binaryOf(p), ec);
    return ec ? 0 : uint64_t(n);
}

QtDateTime fileDate(const fs::path& p) {
    std::error_code ec;
    const auto t = fs::last_write_time(vstpath::binaryOf(p), ec);
    if (ec) return QtDateTime{};
#if defined(_LIBCPP_VERSION)
    // libc++ (Emscripten, macOS) has no clock_cast: through the two clocks' now
    const auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        t - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
#else
    const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(t);
#endif
    const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(sys.time_since_epoch()).count();
    return QtDateTime::fromUnixMs(ms);
}

// QDateTime::operator== in Qt 4: same spec -> compare date and time; the
// local specs (-1 unknown, 0 standard, 1 DST) only differ in how Qt resolved
// DST, so they compare by their fields too; anything else does not match.
bool sameDateTime(const QtDateTime& a, const QtDateTime& b) {
    if (a.spec == b.spec || (a.spec <= 1 && b.spec <= 1)) return a.julianDay == b.julianDay && a.msecs == b.msecs;
    return false;
}

// QFileInfo::completeBaseName.
std::string completeBaseName(const fs::path& p) {
    const std::string f = vstpath::toUtf8(p.filename());
    const size_t dot = f.rfind('.');
    return dot == std::string::npos ? f : f.substr(0, dot);
}

// QFileInfo::suffix, lower-case.
std::string lowerSuffix(const fs::path& p) {
    const std::string f = vstpath::toUtf8(p.filename());
    const size_t dot = f.rfind('.');
    return dot == std::string::npos ? std::string() : vstpath::toLower(f.substr(dot + 1));
}

// QFileInfo::absoluteFilePath ('/' separators).
std::string absolutePath(const fs::path& p) {
    std::error_code ec;
    fs::path a = fs::absolute(p, ec);
    return vstpath::toQtPath((ec ? p : a).lexically_normal());
}

}  // namespace

// 0x4D05A0
VSTPluginProvider::VSTPluginProvider() {
    vstGlobalsAddRef();
    changed = false;
    VSTPluginProvider::loadSettings();
    VSTPluginProvider::scanFolder("::");
}

// 0x4D3CA0
VSTPluginProvider::~VSTPluginProvider() {
    VSTPluginProvider::saveSettings();
    vstGlobalsRelease();
}

// 0x4D0E60
bool VSTPluginProvider::takeChangedFlag() {
    if (!changed) return false;
    changed = false;
    return true;
}

// 0x4D3820
std::string VSTPluginProvider::providerType() const { return std::string(kVstProviderType, 3); }

// 0x4D3850
std::string VSTPluginProvider::displayName() const { return "VST Plugins"; }

// 0x4D46D0
void VSTPluginProvider::showConfig(void* parentWindow) {
    configDialogOpen = true;
    refreshConfigDialog();
    g_vstSteinbergMode = vstUi().execConfigDialog(*this, parentWindow, g_vstSteinbergMode != 0) ? 1 : 0;
    saveSettings();
    pluginsByName.clear();
    vstUi().setConfigDialogEnabled(false);
    vstShowScanSplash("...");
    scanFolder("::");
    vstUi().setConfigDialogEnabled(true);
    configDialogOpen = false;
    changed = true;
}

// 0x4D7B00: qSort'ed QStringList of the effects (the map is already sorted).
std::vector<std::string> VSTPluginProvider::effectNames() {
    std::vector<std::string> out;
    for (const auto& [name, info] : pluginsByName)
        if (!info.isSynth) out.push_back(name);
    return out;
}

// 0x4D7C20
std::vector<std::string> VSTPluginProvider::instrumentNames() {
    std::vector<std::string> out;
    for (const auto& [name, info] : pluginsByName)
        if (info.isSynth) out.push_back(name);
    return out;
}

// 0x4D7D30
std::vector<std::string> VSTPluginProvider::instrumentPaths() {
    std::vector<std::string> out;
    for (const auto& [name, info] : pluginsByName) {
        if (!info.isSynth) continue;
        std::string p = info.fileName;
        std::replace(p.begin(), p.end(), '/', '\\');
        out.push_back(p);
    }
    return out;
}

// 0x4D71A0
FXPlugin* VSTPluginProvider::createPlugin(const std::string& name) {
    auto it = pluginsByName.find(name);
    if (it == pluginsByName.end()) return nullptr;
    VSTPlugin* p = new VSTPlugin(name, it->second.fileName);
    if (!p->aeffect()) {
        delete p;
        return nullptr;
    }
    return p;
}

// 0x4CE540
void VSTPluginProvider::loadSettings() {
    folders = settingStringList("VSTFolders");
    g_vstSteinbergMode = settingInt("VSTSteinbergMode");

    // The folder Steinberg's installers register (HKLM\Software\VST,
    // VSTPluginsPath), appended when it is not listed yet.
    std::string vstPluginsPath;
#if defined(_WIN32)
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software\\VST", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        wchar_t data[0x1000] = {};
        DWORD cbData = 0x2000 - sizeof(wchar_t);
        DWORD type = REG_SZ;
        RegQueryValueExW(key, L"VSTPluginsPath", nullptr, &type, reinterpret_cast<BYTE*>(data), &cbData);
        RegCloseKey(key);
        const int n = WideCharToMultiByte(CP_UTF8, 0, data, -1, nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            std::string s(size_t(n), '\0');
            WideCharToMultiByte(CP_UTF8, 0, data, -1, s.data(), n, nullptr, nullptr);
            s.resize(size_t(n - 1));
            vstPluginsPath = s;
        }
    }
#endif
    if (!vstPluginsPath.empty() && std::find(folders.begin(), folders.end(), vstPluginsPath) == folders.end())
        folders.push_back(vstPluginsPath);

    const std::vector<uint8_t> cache = settingBytes("VSTCache");
    BigEndianStream s(cache);
    s >> cacheByPath;
    s >> cacheByMd5;
}

// 0x4D0E70
void VSTPluginProvider::clearCache() {
    setSettingBytes("VSTCache", {});
    syncSettings();
}

// 0x4D2B20
void VSTPluginProvider::saveSettings() {
    setSettingStringList("VSTFolders", folders);
    setSettingInt("VSTSteinbergMode", g_vstSteinbergMode);
    BigEndianStream s;
    s << cacheByPath;
    s << cacheByMd5;
    setSettingBytes("VSTCache", s.takeData());
    syncSettings();
}

// 0x4D3880. MED did not save the disabled entry before loading the DLL: a
// plugin that crashes during the probe is only blacklisted if the settings
// were saved for another reason first.
void VSTPluginProvider::probePlugin(const std::string& path, const MD5Hash& md5, VSTPluginInfo& info) {
    vstShowScanSplash(path);
    const fs::path p = vstpath::fromUtf8(path);
    info.fileSize = fileSize(p);
    info.fileDate = fileDate(p);
    info.fileMD5 = md5;
    info.fileName = absolutePath(p);
    info.pluginName = completeBaseName(p);
    info.disabled = true;
    std::error_code ec;
    if (!fs::exists(p, ec)) return;

    cacheByPath[vstpath::toLower(info.fileName)].copyFields(info);
    cacheByMd5[md5].copyFields(info);

    SharedLibrary lib;
    if (!lib.load(path)) return;
    PluginEntryProc entry = reinterpret_cast<PluginEntryProc>(lib.resolve("VSTPluginMain"));
    if (!entry) entry = reinterpret_cast<PluginEntryProc>(lib.resolve("main"));
    if (!entry) return;  // unloaded with lib

    if (lib.resolve("workspaceVST")) {
        // A "workspace" plugin: an instrument without probing its AEffect.
        info.pluginTag = 0x56534C57;  // 'VSLW'
        info.isSynth = true;
        info.disabled = false;
    } else {
        AEffect* e = vstCallPluginMain(entry);
        if (e) {
            info.pluginTag = uint32_t(e->uniqueID);
            if (e->uniqueID && e->magic == kEffectMagic) {
                const VstInt32 outs = e->numOutputs;
                if (outs && (outs == 1 || (outs & 1) == 0)) {
                    info.disabled = false;
                    info.isSynth = ((e->flags >> 8) & 1) != 0;
                }
            }
            // effClose without effOpen, as MED did; skipped without a dispatcher.
            if (e->dispatcher) AEffect_dispatch(e, effClose, 0, 0, nullptr, 0.0f);
        }
    }
    lib.unload();

    cacheByPath[vstpath::toLower(info.fileName)].copyFields(info);
    cacheByMd5[md5].copyFields(info);
    addPlugin(info);
    saveSettings();
}

// 0x4D3080
void VSTPluginProvider::addPlugin(VSTPluginInfo info) {
    if (info.disabled) return;
    auto it = pluginsByName.find(info.pluginName);
    if (it == pluginsByName.end()) {
        pluginsByName[info.pluginName].copyFields(info);
        return;
    }
    // Same name, different file: the newer one wins.
    const VSTPluginInfo existing = it->second;
    if (!(existing.fileMD5 == info.fileMD5) && existing.fileDate < info.fileDate) it->second.copyFields(info);
}

// 0x4D0F60
bool VSTPluginProvider::isCacheEntryCurrent(const std::string& path, const VSTPluginInfo& info) const {
    const fs::path p = vstpath::fromUtf8(path);
    return fileSize(p) == info.fileSize && sameDateTime(fileDate(p), info.fileDate);
}

// 0x4CE990
void VSTPluginProvider::scanFolder(const std::string& path) {
    if (path == "::") {
        // Full rescan: settings reloaded (VSTCache included), every folder,
        // then <exeDir>VST, settings saved.
        loadSettings();
        for (size_t i = 0; i < folders.size(); ++i) {
            const std::string f = folders[i];
            scanFolder(f);
        }
        scanFolder(getExeDirectory() + kVstProviderType);
        saveSettings();
        vstUi().hideScanSplash();
        return;
    }

    const fs::path dir = vstpath::fromUtf8(path);
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    // QDir::entryList(): all non-hidden entries, by name ignoring case.
    std::vector<fs::path> entries;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = vstpath::toUtf8(it->path().filename());
        if (n.empty() || n == "." || n == "..") continue;
#if !defined(_WIN32)
        if (n[0] == '.') continue;
#endif
        entries.push_back(it->path());
    }
    std::stable_sort(entries.begin(), entries.end(), [](const fs::path& a, const fs::path& b) {
        return vstpath::toLower(vstpath::toUtf8(a.filename())) < vstpath::toLower(vstpath::toUtf8(b.filename()));
    });

    for (const fs::path& e : entries) {
        if (fs::is_directory(e, ec) && !vstpath::isBundle(e)) {
            scanFolder(absolutePath(e));
            continue;
        }
        if (lowerSuffix(e) != kPluginSuffix) continue;
        const std::string absPath = absolutePath(e);
        const std::string key = vstpath::toLower(absPath);
        auto cached = cacheByPath.find(key);
        if (cached != cacheByPath.end() && isCacheEntryCurrent(absPath, cached->second)) {
            addPlugin(cached->second);
            continue;
        }
        const MD5Hash md5 = computeFileMD5(vstpath::toUtf8(vstpath::binaryOf(e)));
        auto known = cacheByMd5.find(md5);
        if (known == cacheByMd5.end()) {
            VSTPluginInfo info;
            probePlugin(absPath, md5, info);
            continue;
        }
        // The same DLL, moved or touched: refresh its entry, no probe.
        VSTPluginInfo& m = known->second;
        m.fileSize = fileSize(e);
        m.fileDate = fileDate(e);
        m.fileName = absPath;
        m.fileMD5 = md5;
        cacheByPath[key].copyFields(m);
        addPlugin(m);
    }
}

// 0x4D4030
void VSTPluginProvider::addFolder() {
    const std::string lastDir = settingString("dialogLastVstDir");
    const std::string dir = vstUi().chooseFolder("Select folder with VST plugins to append", lastDir);
    if (dir.empty()) return;
    if ((dir.size() == 3 && dir[1] == ':' && dir[2] == '/') || dir == "/") {
        host().messageBox("The root of the drive cannot be added as a VST folder.", "Information");
        return;
    }
    setSettingString("dialogLastVstDir", dir);
    if (std::find(folders.begin(), folders.end(), dir) != folders.end()) return;
    folders.push_back(dir);
    saveSettings();
    refreshConfigDialog();
    if (configDialogOpen) vstUi().setConfigDialogEnabled(false);
    vstShowScanSplash("...");
    scanFolder("::");
    if (configDialogOpen) vstUi().setConfigDialogEnabled(true);
}

// 0x4D3190: every entry whose native-separator form equals path. MED's
// return value was a leftover register; the port says whether one went.
bool VSTPluginProvider::removeFolder(const std::string& path) {
    bool removed = false;
    for (ptrdiff_t i = ptrdiff_t(folders.size()) - 1; i >= 0; --i) {
        if (vstpath::toNative(folders[size_t(i)]) == path) {
            folders.erase(folders.begin() + i);
            removed = true;
        }
    }
    return removed;
}

// 0x4D4490
void VSTPluginProvider::rescanAll() {
    refreshConfigDialog();
    cacheByPath.clear();
    cacheByMd5.clear();
    pluginsByName.clear();
    saveSettings();
    clearCache();
    loadSettings();
    if (configDialogOpen) vstUi().setConfigDialogEnabled(false);
    vstShowScanSplash("...");
    scanFolder("::");
    if (configDialogOpen) vstUi().setConfigDialogEnabled(true);
}

// 0x4D45B0
void VSTPluginProvider::foldersChanged() {
    saveSettings();
    refreshConfigDialog();
    if (configDialogOpen) vstUi().setConfigDialogEnabled(false);
    vstShowScanSplash("...");
    scanFolder("::");
    if (configDialogOpen) vstUi().setConfigDialogEnabled(true);
}

// 0x4D1050
void VSTPluginProvider::configClosed() {}

// 0x4D3DD0: the folder list with native separators (one item each, icon
// ":/folder_empty.png"); MED also set the cbSteinberg checkbox, which the
// UI gets from execConfigDialog.
void VSTPluginProvider::refreshConfigDialog() {
    if (!configDialogOpen) return;
    std::vector<std::string> native;
    native.reserve(folders.size());
    for (const std::string& f : folders) native.push_back(vstpath::toNative(f));
    vstUi().setConfigFolders(native);
}

}  // namespace med
