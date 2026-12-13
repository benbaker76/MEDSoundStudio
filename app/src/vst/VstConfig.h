// VstConfig (0x4D2000, uic's Ui_VstConfig 0x4D1740 / 0x4D0960): MED's
// "VST Subsystem Configuration" dialog, a QDialog run by
// VSTPluginProvider::showConfig (0x4D46D0). Drawn by VstLayer
// (app/ui/panels/vst.slint, VstUi global); this class keeps its state and
// calls the provider back through VstConfigInterface.
#pragma once

#include <med/VstConfigInterface.h>

#include <functional>
#include <string>
#include <vector>

namespace vst {

class VstConfig {
public:
    // 0x4D2000: the dialog (Qt::WindowStaysOnTopHint) over `iface`;
    // setupUi.
    VstConfig(med::VstConfigInterface* iface, bool steinbergMode);
    // 0x4D2080 (0x4D20F0, 0x4D2110: Qt's deleting destructors):
    // iface->configClosed(), then the dialog goes.
    ~VstConfig();
    VstConfig(const VstConfig&) = delete;
    VstConfig& operator=(const VstConfig&) = delete;

    // 0x4D1740 + 0x4D0960: shows the dialog, binds its buttons (Qt's
    // connectSlotsByName; btnClose's clicked() -> accept()).
    void SetupUi();

    // VSTPluginProvider::refreshConfigDialog 0x4D3DD0: one item per folder.
    void SetFolders(const std::vector<std::string>& folders);
    // QWidget::setEnabled while a scan runs.
    void SetEnabled(bool enabled);
    // cbSteinberg->isChecked()
    bool SteinbergMode() const;

    // The buttons (connectSlotsByName: on_btnAdd_clicked, on_btnRemove_clicked,
    // on_btnRescan_clicked; their bodies were the iface calls).
    void OnBtnAddClicked();
    // 0x4D9A60
    void OnBtnRemoveClicked();
    void OnBtnRescanClicked();
    // A click in the folder list (ExtendedSelection: Ctrl toggles, Shift
    // extends from the last click).
    void OnFolderClicked(int row, bool ctrl, bool shift);

    // After an iface call that changed the folders (the provider only
    // refreshes the dialog itself while showConfig runs, which here returns
    // at once: see HostUi).
    std::function<void()> foldersMayHaveChanged;
    // accept() / reject(): QDialog::exec returns.
    std::function<void()> closed;

private:
    void Publish();

    med::VstConfigInterface* iface_;   // +60
    std::vector<std::string> folders_;
    std::vector<bool> selected_;
    int anchor_ = -1;
};

} // namespace vst
