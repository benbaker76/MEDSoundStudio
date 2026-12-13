#include "vst/VstConfig.h"

#include "App.h"
#include "dialogs/MessageBox.h"

#include <algorithm>

namespace vst {

namespace {
const ::VstUi& Global()
{
    return (*TheApp().ui)->global<::VstUi>();
}
} // namespace

// 0x4D2000
VstConfig::VstConfig(med::VstConfigInterface* iface, bool steinbergMode) : iface_(iface)
{
    Global().set_steinberg(steinbergMode);
}

// 0x4D2080
VstConfig::~VstConfig()
{
    if (iface_)
        iface_->configClosed();
    Global().set_config_shown(false);
    Global().set_config_enabled(true);
    TheApp().dirty = true;
}

// 0x4D1740 / 0x4D0960: the layout and texts are VstLayer's; the window
// title "VST Subsystem Configuration", "VST Plugins Folders:", "&Add
// Folder", "Remove Fol&der", "&Rescan All..." (F5), "Steinberg Mode",
// "Close" (default button, clicked() -> accept()).
void VstConfig::SetupUi()
{
    Global().set_config_enabled(true);
    Global().set_config_shown(true);
    Publish();
    TheApp().dirty = true;
}

// 0x4D3DD0 (the dialog's part): the list is cleared and refilled; the
// selection goes with it.
void VstConfig::SetFolders(const std::vector<std::string>& folders)
{
    folders_ = folders;
    selected_.assign(folders_.size(), false);
    anchor_ = -1;
    Publish();
}

void VstConfig::SetEnabled(bool enabled)
{
    Global().set_config_enabled(enabled);
    TheApp().dirty = true;
}

bool VstConfig::SteinbergMode() const
{
    return Global().get_steinberg();
}

void VstConfig::OnBtnAddClicked()
{
    if (iface_)
        iface_->addFolder();
    if (foldersMayHaveChanged)
        foldersMayHaveChanged();
}

// 0x4D9A60: every selected folder goes through iface->removeFolder (+4),
// then iface->foldersChanged (+12) once; with none selected, a notice.
void VstConfig::OnBtnRemoveClicked()
{
    std::vector<std::string> chosen;
    for (size_t i = 0; i < folders_.size(); i++)
        if (selected_[i])
            chosen.push_back(folders_[i]);
    if (chosen.empty()) {
        ui::MessageBox("Please, select folders to remove.", "Information", ui::MB_OK | ui::MB_ICONINFORMATION);
        return;
    }
    if (!iface_)
        return;
    for (const std::string& f : chosen)
        iface_->removeFolder(f);
    iface_->foldersChanged();
    if (foldersMayHaveChanged)
        foldersMayHaveChanged();
}

void VstConfig::OnBtnRescanClicked()
{
    if (iface_)
        iface_->rescanAll();
    if (foldersMayHaveChanged)
        foldersMayHaveChanged();
}

void VstConfig::OnFolderClicked(int row, bool ctrl, bool shift)
{
    if (row < 0 || size_t(row) >= folders_.size())
        return;
    if (shift && anchor_ >= 0) {
        if (!ctrl)
            selected_.assign(folders_.size(), false);
        const int a = std::min(anchor_, row), b = std::max(anchor_, row);
        for (int i = a; i <= b; i++)
            selected_[size_t(i)] = true;
    } else if (ctrl) {
        selected_[size_t(row)] = !selected_[size_t(row)];
        anchor_ = row;
    } else {
        selected_.assign(folders_.size(), false);
        selected_[size_t(row)] = true;
        anchor_ = row;
    }
    Publish();
}

void VstConfig::Publish()
{
    std::vector<VstFolderRow> rows;
    rows.reserve(folders_.size());
    for (size_t i = 0; i < folders_.size(); i++)
        rows.push_back({slint::SharedString(folders_[i]), bool(selected_[i])});
    Global().set_folders(std::make_shared<slint::VectorModel<VstFolderRow>>(rows));
    TheApp().dirty = true;
}

} // namespace vst
