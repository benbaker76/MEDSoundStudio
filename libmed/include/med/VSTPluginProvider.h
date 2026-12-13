// VSTPluginProvider: finds VST 2 plugin DLLs in the configured folders,
// probes and caches them, and creates VSTPlugins by name (vftables B61F44 /
// B61F24, 40 bytes in MED).
//
// Settings (MED: QSettings at +8, organization "RBF Software"; here
// io.config's store, same keys):
//   VSTFolders        string list  folders (+16)
//   VSTSteinbergMode  int          g_vstSteinbergMode
//   VSTCache          bytes        BigEndianStream << cacheByPath << cacheByMd5
//   dialogLastVstDir  string       last folder picked in addFolder
//
// Scanning (scanFolder("::")): every configured folder plus <exeDir>VST,
// recursively, *.dll (suffix compared lower-case; *.so outside Windows). A
// DLL whose cacheByPath entry is current (size + date) is taken from the
// cache; else its MD5 is looked up in cacheByMd5 (moved / touched file:
// entry refreshed); else probePlugin() loads it. The probe first puts a
// disabled=true entry in the caches, but MED did not save them before
// loading the DLL, so a plugin that crashes during the probe is only
// blacklisted if the settings got saved in between.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "med/FXPluginProvider.h"
#include "med/MD5Hash.h"
#include "med/VSTPluginInfo.h"
#include "med/VstConfigInterface.h"

namespace med {

class VSTPluginProvider : public FXPluginProvider, public VstConfigInterface {
public:
    // 0x4D05A0: vstGlobalsAddRef, loadSettings, scanFolder("::").
    VSTPluginProvider();
    // 0x4D3CA0 (dtor), 0x4D46B0 (scalar deleting), 0x4D1650 (VstConfigInterface
    // this-4 thunk): saveSettings, vstGlobalsRelease.
    ~VSTPluginProvider() override;

    // --- FXPluginProvider ---
    // +0 0x4D0E60: returns and clears `changed`.
    bool takeChangedFlag() override;
    // +4 0x4D3820: kVstProviderType "VST".
    std::string providerType() const override;
    // +8 0x4D3850: "VST Plugins".
    std::string displayName() const override;
    // +12 0x4D46D0: vstUi().execConfigDialog(*this, parent, steinbergMode);
    // g_vstSteinbergMode = result; saveSettings; pluginsByName.clear();
    // splash; scanFolder("::"); changed = true.
    void showConfig(void* parentWindow) override;
    // +16 0x4D7B00: pluginsByName keys with !isSynth (sorted: std::map order).
    std::vector<std::string> effectNames() override;
    // +20 0x4D7C20: keys with isSynth.
    std::vector<std::string> instrumentNames() override;
    // +24 0x4D7D30: fileName of the synths, '/' replaced by '\\'.
    std::vector<std::string> instrumentPaths() override;
    // +28 0x4D71A0: new VSTPlugin(name, pluginsByName[name].fileName);
    // deleted and nullptr when its AEffect did not load.
    FXPlugin* createPlugin(const std::string& name) override;

    // --- VST provider virtuals (+36..+60) ---
    // +36 0x4CE540: folders, steinbergMode, VSTCache; on Windows also
    // HKLM\Software\VST "VSTPluginsPath" appended to folders when missing.
    virtual void loadSettings();
    // +40 0x4D0E70: VSTCache = empty, sync.
    virtual void clearCache();
    // +44 0x4D2B20: VSTFolders, VSTSteinbergMode, VSTCache; sync.
    virtual void saveSettings();
    // +48 0x4D3880: fills `info` from the file (size, date, md5, fileName =
    // absolute path, pluginName = base name, disabled = true) and stores it
    // in both caches (not saved); then loads the DLL (no VSTPluginMain /
    // main: return): "workspaceVST" export -> pluginTag 'VSLW', synth,
    // enabled; else VSTPluginMain / main with vstAudioMasterCallback:
    // pluginTag = uniqueID, enabled when uniqueID != 0, magic is 'VstP' and
    // numOutputs is 1 or even (not 0), isSynth = flags & effFlagsIsSynth;
    // effClose (no effOpen), unload; caches updated, addPlugin, saveSettings.
    virtual void probePlugin(const std::string& path, const MD5Hash& md5, VSTPluginInfo& info);
    // +52 0x4D3080: unless info.disabled, pluginsByName[info.pluginName] =
    // info; on a name clash with a different MD5 the newer file (fileDate)
    // wins (copyFields).
    virtual void addPlugin(VSTPluginInfo info);
    // +56 0x4D0F60: file size == info.fileSize && lastModified == info.fileDate.
    virtual bool isCacheEntryCurrent(const std::string& path, const VSTPluginInfo& info) const;
    // +60 0x4CE990: "::" = full rescan (see top); else one folder, recursive.
    virtual void scanFolder(const std::string& path);

    // --- VstConfigInterface ---
    // +0 0x4D4030: vstUi().chooseFolder("Select folder with VST plugins to
    // append", dialogLastVstDir); remember it; append if new; save; rescan.
    void addFolder() override;
    // +4 0x4D3190: removes every folder equal to path (native separators).
    bool removeFolder(const std::string& path) override;
    // +8 0x4D4490: clear both caches and pluginsByName, save, clearCache,
    // loadSettings, full rescan with the dialog disabled.
    void rescanAll() override;
    // +12 0x4D45B0: save, refresh dialog, full rescan with the dialog disabled.
    void foldersChanged() override;
    // +16 0x4D1050: empty.
    void configClosed() override;

    // 0x4D3DD0: vstUi().setConfigFolders(folders) while the dialog is open.
    void refreshConfigDialog();

    const std::vector<std::string>& folderList() const { return folders; }

private:
    // +8 QSettings: replaced by io.config (see file comment).
    std::vector<std::string> folders;                 // +16 QStringList VSTFolders
    VstCacheByPath cacheByPath;                       // +20 key = lower-case absolute path
    VstCacheByMd5 cacheByMd5;                         // +24
    std::map<std::string, VSTPluginInfo> pluginsByName;  // +28 QMap<QString,VSTPluginInfo> (sorted)
    bool configDialogOpen = false;                    // +32 QPointer<VstConfig>: the dialog is ui.vst's
    bool changed = false;                             // +36
};

}  // namespace med
