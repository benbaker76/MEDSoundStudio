#include "vst/VSTWidget.h"

#include "App.h"
#include "dialogs/MessageBox.h"
#include "vst/HostUi.h"

#include <med/VSTPluginProxy.h>

#include <algorithm>
#include <chrono>
#include <filesystem>

namespace vst {

namespace {
constexpr const char* Prefix = "[Sys] ";
}

// 0x4C6DD0
VSTWidget::VSTWidget(int id, int slot, med::VstEditorClient& client, SDL_Window* parent, const std::string& title)
    : id_(id), slot_(slot), client_(&client), title_(title)
{
    native_ = NativeWindow::Create(title_.empty() ? std::string("VST") : title_, parent);
    if (native_)
        native_->onClose = [this] { CloseByUser(); };
    idleTimer_.start(slint::TimerMode::Repeated, std::chrono::milliseconds(40), [this] { Tick25(); });
}

// 0x4C6EE0
VSTWidget::~VSTWidget()
{
    idleTimer_.stop();
    if (generic_)
        TheApp().editors.Detach(slot_, generic_.get());
    if (!editorClosed_ && client_) {
        int x = 0, y = 0;
        Position(x, y);
        client_->editorClosed(x, y);   // effEditClose (15)
    }
    generic_.reset();
    native_.reset();
    TheApp().dirty = true;
}

void VSTWidget::Tick25()
{
    if (!client_)
        return;
    client_->editorIdle();
    if (generic_)
        generic_->UpdateControls();
}

bool VSTWidget::HasNativeEditor() const
{
    return native_ && ChildWindow(native_->Handle()) != nullptr;
}

// VSTPlugin::showEditor / idle: the host widget gets the plug-in's size,
// the container w >= 400 and h + 32 (its preset bar).
void VSTWidget::Resize(int hostW, int hostH, int containerW, int containerH)
{
    (void)containerH;
    hostW_ = hostW;
    hostH_ = hostH;
    containerW_ = containerW;
    if (native_ && nativeUsed_)
        native_->Resize(hostW, hostH);
    if (onChanged)
        onChanged(this);
}

// 0x4D6AD0's show: placed where it was last (getState kept the position)
// or where the system puts it, then raised.
void VSTWidget::Show(int x, int y)
{
    if (visible_) {
        if (nativeUsed_)
            native_->Raise();
        return;
    }
    // The native window stays (hidden) while the plug-in may still look
    // at its handle; it is shown only when the plug-in drew into it.
    nativeUsed_ = HasNativeEditor();
    if (!nativeUsed_ && !generic_)
        RefreshControls();
    if (nativeUsed_)
        native_->Resize(hostW_ > 0 ? hostW_ : 400, hostH_ > 0 ? hostH_ : 100);
    if (!placed_) {
        if (x != -1000 || y != -1000) {
            x_ = float(x);
            y_ = float(y);
        } else {
            x_ = float(60 + 24 * (id_ % 8));
            y_ = float(90 + 24 * (id_ % 8));
        }
        placed_ = true;
    }
    visible_ = true;
    if (nativeUsed_)
        native_->Show(x, y);
    if (onChanged)
        onChanged(this);
}

bool VSTWidget::Position(int& x, int& y) const
{
    if (nativeUsed_ && native_->Position(x, y))
        return true;
    if (!placed_)
        return false;
    x = int(x_);
    y = int(y_);
    return true;
}

// VSTPluginProxy::buildGenericEditor 0x4CC1D0 for a plug-in that made no
// window of its own; the preset combo box's index as 0x4CF8E0 chose it.
void VSTWidget::RefreshControls()
{
    if (!client_)
        return;
    med::VSTPluginProxy& p = client_->presets();
    preset_ = p.currentPreset();
    if (!HasNativeEditor() && !generic_) {
        generic_ = std::make_unique<GenericEditor>(p);
        TheApp().editors.Attach(slot_, generic_.get(), "vst");
    } else if (generic_) {
        generic_->UpdateControls();
    }
    if (onChanged)
        onChanged(this);
}

void VSTWidget::Moved(float x, float y)
{
    x_ = x;
    y_ = y;
}

// 0x4D4870 (queued from the combo box's currentIndexChanged).
void VSTWidget::PresetChosen(int index)
{
    if (!client_ || index == preset_)
        return;
    preset_ = index;
    client_->presets().programChange(index);
    if (generic_)
        generic_->UpdateControls();   // loadPresetFile repainted the sliders
    TheApp().dirty = true;
}

// 0x4CD570: QInputDialog::getItem("Save Preset", "New Preset Name", the
// presets without "[Sys] ", editable). Asked by HostUi.
std::vector<std::string> VSTWidget::PresetNamesForSaving() const
{
    std::vector<std::string> names;
    if (!client_)
        return names;
    for (const std::string& n : client_->presets().presets())
        names.push_back(n.rfind(Prefix, 0) == 0 ? n.substr(std::char_traits<char>::length(Prefix)) : n);
    return names;
}

// 0x4CD570 after the name: writePresetFile's "Overwrite preset" question
// is asked here first (libmed's own is answered Yes by the host).
void VSTWidget::SavePresetNamed(const std::string& name)
{
    if (!client_)
        return;
    med::VSTPluginProxy& p = client_->presets();
    // (the window may be gone when the question is answered)
    auto save = [id = id_, name] {
        VSTWidget* w = FindEditor(id);
        if (!w || !w->client_)
            return;
        w->client_->presets().savePreset(name);
        if (med::VSTPluginProxy::isValidPresetName(name))
            w->preset_ = 0;   // refreshPresetList refilled the combo box (signals blocked)
        if (w->onChanged)
            w->onChanged(w);
    };
    std::error_code ec;
    const std::string path = p.presetDirectory() + "/" + name + ".fxp";
    const std::filesystem::path file(reinterpret_cast<const char8_t*>(path.c_str()));
    if (!name.empty() && med::VSTPluginProxy::isValidPresetName(name) && std::filesystem::exists(file, ec)) {
        ui::MessageBox("A preset with this name already exists. Do you want to overwrite?", "Overwrite preset",
                       ui::MB_YESNO | ui::MB_ICONQUESTION, [save](int r) {
                           if (r == ui::IDYES)
                               save();
                       });
        return;
    }
    save();
}

// 0x4CCEA0: the error cases are libmed's; a user preset is confirmed here
// ("Are you sure?", Yes / No) before it goes.
void VSTWidget::DeletePreset()
{
    if (!client_)
        return;
    med::VSTPluginProxy& p = client_->presets();
    const int index = preset_;
    auto remove = [id = id_, index] {
        VSTWidget* w = FindEditor(id);
        if (!w || !w->client_)
            return;
        if (w->client_->presets().deletePreset(index))
            w->preset_ = 0;   // as after savePreset
        if (w->onChanged)
            w->onChanged(w);
    };
    if (p.userPresetCount() == 0 || index < 0 || index >= p.userPresetCount()) {
        remove();
        return;
    }
    ui::MessageBox("Are you sure?", "Delete preset", ui::MB_YESNO | ui::MB_ICONQUESTION, [remove](int r) {
        if (r == ui::IDYES)
            remove();
    });
}

void VSTWidget::MarkClosed()
{
    editorClosed_ = true;
}

void VSTWidget::CloseByUser()
{
    if (onUserClosed)
        onUserClosed(this);   // deletes this
}

VstEditorRow VSTWidget::Row() const
{
    VstEditorRow r;
    r.id = id_;
    r.title = slint::SharedString(title_);
    r.x = x_;
    r.y = y_;
    const float width = generic_ ? std::max(float(containerW_), GenericEditor::ContentWidth + 14.0f)
                                 : float(std::max(containerW_, 400));
    r.width = width;
    r.host_height = generic_ ? generic_->HostHeight() : 0.0f;
    r.slot = slot_;
    std::vector<slint::SharedString> names;
    if (client_)
        for (const std::string& n : client_->presets().presets())
            names.emplace_back(n);
    r.presets = std::make_shared<slint::VectorModel<slint::SharedString>>(names);
    r.preset = preset_;
    r.native = nativeUsed_;
    return r;
}

} // namespace vst
