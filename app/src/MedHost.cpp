#include "MedHost.h"

#include "App.h"
#include "Commands.h"
#include "LangStrings.h"
#include "dialogs/MessageBox.h"
#include "ui/HostEvents.h"

#include <med/AppState.h>

#include <cstdio>
#include <thread>
#include <vector>

namespace {

// UI-thread work: queued through Slint's event loop from any thread.
template <typename F>
void OnUi(F&& f)
{
    slint::invoke_from_event_loop(std::forward<F>(f));
}

// Now when on the UI thread (MED's SendMessage), else queued (PostMessage).
template <typename F>
void NowOrOnUi(F&& f)
{
    if (std::this_thread::get_id() == TheApp().uiThread)
        f();
    else
        OnUi(std::forward<F>(f));
}

std::vector<std::string> g_statusStack;   // StatusMsg's stack (g_app+1564)

void ShowTopStatus()
{
    SetStatus(g_statusStack.empty() ? std::string() : g_statusStack.back());
}

} // namespace

void MedHost::notify(med::MainMsg msg, uintptr_t wParam, intptr_t lParam)
{
    OnUi([msg, wParam, lParam] {
        App& app = TheApp();
        switch (msg) {
        case med::MainMsg::SongChanged:
        case med::MainMsg::TitleChanged:
        case med::MainMsg::InstrumentsChanged:
        case med::MainMsg::InstrumentChanged:
            SongChanged();
            break;
        case med::MainMsg::RefreshPosition:
            // EventScheduler::process sends one per refreshPending == 0.
            med::app().refreshPending = 0;
            app.dirty = true;
            break;
        case med::MainMsg::PlayState:
            commands::RefreshStates();
            app.dirty = true;
            break;
        case med::MainMsg::ErrorText:
            SetStatus(reinterpret_cast<const char*>(lParam) ? reinterpret_cast<const char*>(lParam) : "");
            break;
        default:
            app.dirty = true;
            break;
        }
        ui::dispatch::MainMsg(msg, wParam, lParam);
    });
}

void MedHost::notifyInstrWindow(med::InstrWindow w, med::InstrMsg msg, uintptr_t wParam, intptr_t lParam)
{
    OnUi([w, msg, wParam, lParam] {
        TheApp().dirty = true;
        ui::dispatch::InstrMsg(w, msg, wParam, lParam);
    });
}

void MedHost::notifyWindow(int windowId, uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    OnUi([windowId, msg, wParam, lParam] {
        TheApp().dirty = true;
        ui::dispatch::WindowMsg(windowId, msg, wParam, lParam);
    });
}

void MedHost::refreshControl(int id)
{
    OnUi([id] {
        commands::RefreshControl(id);
        ui::dispatch::RefreshControl(id, false);
    });
}

void MedHost::reinitControl(int id)
{
    OnUi([id] {
        commands::RefreshControl(id);
        ui::dispatch::RefreshControl(id, true);
    });
}

void MedHost::setSpinPos(int id, int pos)
{
    NowOrOnUi([id, pos] { ui::dispatch::SetSpinPos(id, pos); });
}

void MedHost::clearSelection()
{
    NowOrOnUi([] { if (auto& f = ui::Tracker().clearSelection) f(); TheApp().dirty = true; });
}

void MedHost::invalidateCells(int track0, int line0, int track1, int line1)
{
    NowOrOnUi([=] { if (auto& f = ui::Tracker().invalidateCells) f(track0, line0, track1, line1); TheApp().dirty = true; });
}

void MedHost::setCurrentTrack(int track)
{
    NowOrOnUi([track] { if (auto& f = ui::Tracker().setCurrentTrack) f(track); TheApp().dirty = true; });
}

void MedHost::setCmdPage(int page)
{
    NowOrOnUi([page] { if (auto& f = ui::Tracker().setCmdPage) f(page); TheApp().dirty = true; });
}

void MedHost::advanceAfterNoteEntry(int line, int track, uint8_t instr)
{
    NowOrOnUi([=] { if (auto& f = ui::Tracker().advanceAfterNoteEntry) f(line, track, instr); TheApp().dirty = true; });
}

std::string MedHost::string(int id)
{
    return strings::Get(id);
}

med::MsgBoxResult MedHost::messageBox(const std::string& text, const std::string& caption, med::MsgBoxButtons buttons)
{
    // MED's MessageBox was modal and synchronous; the window's is not (the
    // event loop goes on). A notice (OK only) is shown and OK returned at
    // once; a question libmed asks takes its default answer (Yes / OK) and
    // is logged. The UI's own questions use ui::MessageBox with a callback.
    std::fprintf(stderr, "[%s] %s\n", caption.c_str(), text.c_str());
    if (buttons == med::MsgBoxButtons::Ok) {
        ui::MessageBox(text, caption, ui::MB_OK | ui::MB_ICONEXCLAMATION);
        return med::MsgBoxResult::Ok;
    }
    SetStatus(text);
    return buttons == med::MsgBoxButtons::Ok || buttons == med::MsgBoxButtons::OkCancel ? med::MsgBoxResult::Ok
                                                                                        : med::MsgBoxResult::Yes;
}

void MedHost::log(const std::string& text)
{
    if (SDL_GetHintBoolean("MED_TRACE", false))
        std::fputs(text.c_str(), stderr);
}

void MedHost::pushStatus(const std::string& text)
{
    OnUi([text] { g_statusStack.push_back(text); ShowTopStatus(); });
}

void MedHost::popStatus()
{
    OnUi([] { if (!g_statusStack.empty()) g_statusStack.pop_back(); ShowTopStatus(); });
}

void MedHost::showStatusTimed(const std::string& text)
{
    OnUi([text] { SetStatus(text); });
}

void MedHost::postCommand(int commandId)
{
    OnUi([commandId] { commands::Run(commandId); });
}
