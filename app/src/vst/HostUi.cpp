#include "vst/HostUi.h"

#include "App.h"
#include "Commands.h"
#include "editor/Slots.h"
#include "ui/Startup.h"
#include "vst/NativeWindow.h"
#include "vst/VSTWidget.h"
#include "vst/VstConfig.h"

#include <med/FXEngine.h>
#include <med/FXPlugin.h>
#include <med/VSTPluginProvider.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <vector>

namespace vst {

namespace {

const ::VstUi& Global()
{
    return (*TheApp().ui)->global<::VstUi>();
}

// QDir::toNativeSeparators.
std::string Native(std::string s)
{
#if defined(_WIN32)
    std::replace(s.begin(), s.end(), '/', '\\');
#endif
    return s;
}

class HostUi final : public med::VstUi {
public:
    // ---- the main window (QApplication::activeWindow) ----
    void* mainWindow() override { return TheApp().window; }

    // ---- VstConfig (VSTPluginProvider::showConfig 0x4D46D0) ----
    bool execConfigDialog(med::VstConfigInterface& iface, void* /*parent*/, bool steinbergMode) override
    {
        if (closing_)
            return closingResult_;   // the dialog has closed: exec's answer
        if (config_)
            return steinbergMode;    // already open (MED's was modal: cannot happen)
        provider_ = dynamic_cast<med::VSTPluginProvider*>(&iface);
        med::fxengine_ref();          // the provider must outlive the dialog
        config_ = std::make_unique<VstConfig>(&iface, steinbergMode);
        config_->foldersMayHaveChanged = [this] { RefreshFolders(); };
        config_->SetupUi();
        config_->SetFolders(folders_);
        return steinbergMode;
    }

    void setConfigFolders(const std::vector<std::string>& folders) override
    {
        folders_ = folders;
        if (config_)
            config_->SetFolders(folders);
    }

    void setConfigDialogEnabled(bool enabled) override
    {
        if (config_)
            config_->SetEnabled(enabled);
    }

    std::string chooseFolder(const std::string& title, const std::string& startDir) override
    {
        if (chosenFolder_) {
            std::string dir = std::move(*chosenFolder_);
            chosenFolder_.reset();
            return dir;
        }
        StartFolderChooser(title, startDir);
        return {};
    }

    // ---- the scan splash ----
    void showScanSplash(const std::string& message) override
    {
        Global().set_splash_text(slint::SharedString(message));
        SetStatus(message);
        TheApp().dirty = true;
    }
    void hideScanSplash() override
    {
        Global().set_splash_text("");
        SetStatus("");
        TheApp().dirty = true;
    }

    // ---- editor windows ----
    med::VstEditorWindow createEditorWindow(med::VstEditorClient& client, void* parent,
                                            const std::string& title) override
    {
        const int slot = AllocSlot();
        if (slot < 0)
            return {};
        auto* parentWindow = parent ? static_cast<SDL_Window*>(parent) : TheApp().window;
        auto w = std::make_unique<VSTWidget>(nextId_++, slot, client, parentWindow, title);
        w->onChanged = [this](VSTWidget*) { Sync(); };
        w->onUserClosed = [this](VSTWidget* x) {
            // Destroyed once the event that closed it has unwound.
            const int id = x->Id();
            slint::invoke_from_event_loop([this, id] { Erase(id, false); });
        };
        med::VstEditorWindow ew{w.get(), w->NativeHost()};
        editors_.push_back(std::move(w));
        return ew;
    }

    void resizeEditorWindow(const med::VstEditorWindow& w, int hostW, int hostH, int containerW,
                            int containerH) override
    {
        if (VSTWidget* x = Of(w))
            x->Resize(hostW, hostH, containerW, containerH);
    }

    void showEditorWindow(const med::VstEditorWindow& w, int x, int y) override
    {
        if (VSTWidget* e = Of(w))
            e->Show(x, y);
    }

    void destroyEditorWindow(const med::VstEditorWindow& w, int& x, int& y) override
    {
        VSTWidget* e = Of(w);
        if (!e)
            return;
        e->Position(x, y);
        e->MarkClosed();
        Erase(e->Id(), true);
    }

    bool isEditorWindowVisible(const med::VstEditorWindow& w) override
    {
        VSTWidget* e = Of(w);
        return e && e->Visible();
    }

    bool nativeWindowSize(void* handle, int& w, int& h) override { return NativeSize(handle, w, h); }
    void* nativeChildWindow(void* nativeHost) override { return ChildWindow(nativeHost); }

    bool editorWindowPos(const med::VstEditorWindow& w, int& x, int& y) override
    {
        VSTWidget* e = Of(w);
        return e && e->Position(x, y);
    }

    void refreshEditorControls(const med::VstEditorWindow& w) override
    {
        if (VSTWidget* e = Of(w))
            e->RefreshControls();
    }

    // ---- for the window's callbacks ----
    void Bind();
    VSTWidget* Find(int id)
    {
        for (auto& e : editors_)
            if (e->Id() == id)
                return e.get();
        return nullptr;
    }

private:
    VSTWidget* Of(const med::VstEditorWindow& w)
    {
        for (auto& e : editors_)
            if (e.get() == w.window)
                return e.get();
        return nullptr;
    }

    int AllocSlot()
    {
        for (int s = editor::slot::Vst + 1; s < editor::slot::Main; s++) {
            bool used = false;
            for (auto& e : editors_)
                used = used || e->Slot() == s;
            if (!used)
                return s;
        }
        return -1;
    }

    void Erase(int id, bool quiet)
    {
        (void)quiet;
        auto it = std::find_if(editors_.begin(), editors_.end(), [id](const auto& e) { return e->Id() == id; });
        if (it == editors_.end())
            return;
        std::unique_ptr<VSTWidget> gone = std::move(*it);
        editors_.erase(it);
        gone.reset();   // ~VSTWidget: editorClosed unless MarkClosed
        Sync();
    }

    // VstLayer's frames, in stacking order (the last on top). Rebuilt
    // whole: a frame's own drag offset starts again from its recorded place.
    void Sync()
    {
        if (!TheApp().ui)
            return;
        std::vector<VstEditorRow> rows;
        for (auto& e : editors_)
            if (e->Visible())
                rows.push_back(e->Row());
        Global().set_editors(std::make_shared<slint::VectorModel<VstEditorRow>>(rows));
        TheApp().dirty = true;
    }

    void Raise(int id)
    {
        auto it = std::find_if(editors_.begin(), editors_.end(), [id](const auto& e) { return e->Id() == id; });
        if (it == editors_.end() || it + 1 == editors_.end())
            return;
        std::unique_ptr<VSTWidget> top = std::move(*it);
        editors_.erase(it);
        editors_.push_back(std::move(top));
        Sync();
    }

    void RefreshFolders()
    {
        if (!provider_ || !config_)
            return;
        std::vector<std::string> native;
        for (const std::string& f : provider_->folderList())
            native.push_back(Native(f));
        folders_ = native;
        config_->SetFolders(native);
    }

    // The dialog closed (Close, Esc, its close box): QDialog::exec returned.
    void ConfigClosed()
    {
        if (!config_)
            return;
        const bool steinberg = config_->SteinbergMode();
        config_.reset();   // ~VstConfig: iface->configClosed()
        if (provider_) {
            closing_ = true;
            closingResult_ = steinberg;
            provider_->showConfig(mainWindow());
            closing_ = false;
        }
        provider_ = nullptr;
        med::fxengine_unref();
    }

    // QFileDialog::getExistingDirectory, answered later.
    void StartFolderChooser(const std::string& title, const std::string& startDir)
    {
        const SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title.c_str());
        if (!startDir.empty())
            SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, startDir.c_str());
        SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, TheApp().window);
        SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFOLDER, &HostUi::FolderChosen, this, props);
        SDL_DestroyProperties(props);
    }

    static void SDLCALL FolderChosen(void* user, const char* const* list, int)
    {
        if (!list || !list[0])
            return;   // cancelled or failed
        std::string dir = list[0];
        std::replace(dir.begin(), dir.end(), '\\', '/');   // Qt gave '/' separators
        while (dir.size() > 1 && dir.back() == '/' && !(dir.size() == 3 && dir[1] == ':'))
            dir.pop_back();
        auto* self = static_cast<HostUi*>(user);
        slint::invoke_from_event_loop([self, dir] {
            if (!self->config_)
                return;
            self->chosenFolder_ = dir;
            self->config_->OnBtnAddClicked();   // addFolder again: chooseFolder answers now
            self->chosenFolder_.reset();
        });
    }

    std::unique_ptr<VstConfig> config_;
    med::VSTPluginProvider* provider_ = nullptr;
    std::vector<std::string> folders_;
    bool closing_ = false;
    bool closingResult_ = false;
    std::optional<std::string> chosenFolder_;

    std::vector<std::unique_ptr<VSTWidget>> editors_;   // stacking order
    int nextId_ = 1;
    int savingId_ = 0;   // the editor whose "Save As..." is asking
};

// Never destroyed: the plug-ins (in the immortal song state) may outlive
// every static.
HostUi& TheHostUi()
{
    static HostUi* ui = new HostUi;
    return *ui;
}

void HostUi::Bind()
{
    const ::VstUi& g = Global();
    g.on_folder_clicked([this](int row, bool ctrl, bool shift) {
        if (config_)
            config_->OnFolderClicked(row, ctrl, shift);
    });
    g.on_add_folder([this] {
        if (config_)
            config_->OnBtnAddClicked();
    });
    g.on_remove_folder([this] {
        if (config_)
            config_->OnBtnRemoveClicked();
    });
    g.on_rescan_all([this] {
        if (config_)
            config_->OnBtnRescanClicked();
    });
    g.on_config_close([this] { ConfigClosed(); });

    g.on_editor_close([this](int id) {
        if (VSTWidget* e = Find(id))
            e->CloseByUser();
    });
    g.on_editor_moved([this](int id, float x, float y) {
        if (VSTWidget* e = Find(id))
            e->Moved(x, y);
        Raise(id);
    });
    g.on_editor_raise([](int) {});
    g.on_editor_preset([this](int id, int index) {
        if (VSTWidget* e = Find(id))
            e->PresetChosen(index);
    });
    g.on_editor_save([this](int id) {
        VSTWidget* e = Find(id);
        if (!e)
            return;
        savingId_ = id;
        std::vector<slint::SharedString> names;
        for (const std::string& n : e->PresetNamesForSaving())
            names.emplace_back(n);
        // QInputDialog::getItem's current item 0 starts the text
        Global().set_save_name(names.empty() ? slint::SharedString() : names.front());
        Global().set_save_current(names.empty() ? -1 : 0);
        Global().set_save_names(std::make_shared<slint::VectorModel<slint::SharedString>>(names));
        Global().set_save_shown(true);
        TheApp().dirty = true;
    });
    g.on_save_ok([this] {
        const std::string name(Global().get_save_name().data(), Global().get_save_name().size());
        Global().set_save_shown(false);
        TheApp().dirty = true;
        if (VSTWidget* e = Find(savingId_))
            e->SavePresetNamed(name);
    });
    g.on_save_cancel([] {
        Global().set_save_shown(false);
        TheApp().dirty = true;
    });
    g.on_editor_delete([this](int id) {
        if (VSTWidget* e = Find(id))
            e->DeletePreset();
    });
}

} // namespace

VSTWidget* FindEditor(int id)
{
    return TheHostUi().Find(id);
}

MED_UI_STARTUP(60)
{
    med::setVstUi(&TheHostUi());
    TheHostUi().Bind();

    // 0x449460 cmd_fxEngineCommand (OctaMEDWin's case 0x9D75, "VST
    // System..."): the engine's showConfig, i.e. VstConfig.
    commands::Register(40309, {[] { med::cmd_fxEngineCommand(); }});

    // A check aid, as MED_PROBE: MED_VST_EDITOR=<plug-in name> opens that
    // plug-in's editor at start (the plug-in is kept until the program ends).
    if (const char* name = SDL_getenv("MED_VST_EDITOR")) {
        const std::string plugin = name;
        slint::Timer::single_shot(std::chrono::milliseconds(0), [plugin] {
            med::FXEngine* engine = med::fxengine_ref();
            med::FXPlugin* kept = engine ? engine->createPlugin(plugin) : nullptr;   // never deleted
            if (kept)
                kept->showEditor(true);
            else
                SDL_Log("MED_VST_EDITOR: no plug-in \"%s\"", plugin.c_str());
        });
    }
}

} // namespace vst
