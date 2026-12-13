// VstConfigInterface: what the VST plugin-folder dialog (VstConfig, ui.vst)
// calls back into. Implemented by VSTPluginProvider as its second base
// (at provider+4 in MED, vftable B61F24).
#pragma once

#include <string>

namespace med {

class VstConfigInterface {
public:
    // 0x4C5100
    VstConfigInterface() = default;
    VstConfigInterface(const VstConfigInterface&) = delete;
    VstConfigInterface& operator=(const VstConfigInterface&) = delete;

    virtual void addFolder() = 0;                           // +0  "Add..." (VstConfig::on_btnAdd_clicked)
    virtual bool removeFolder(const std::string& path) = 0; // +4  per selected item (on_btnRemove_clicked 0x4D9A60)
    virtual void rescanAll() = 0;                           // +8  "Rescan" / F5
    virtual void foldersChanged() = 0;                      // +12 after a batch of removeFolder
    virtual void configClosed() = 0;                        // +16 empty in VSTPluginProvider (0x4D1050)
    // +20 0x4C4B60 (dtor), 0x4C4B70 (scalar deleting)
    virtual ~VstConfigInterface() = default;
};

}  // namespace med
