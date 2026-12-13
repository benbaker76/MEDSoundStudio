#include "MedHost.h"

#include "App.h"
#include "Commands.h"
#include "LangStrings.h"

#include <med/AppState.h>

#include <cstdio>
#include <vector>

namespace {

// UI-thread work: queued through Slint's event loop from any thread.
template <typename F>
void OnUi(F&& f)
{
    slint::invoke_from_event_loop(std::forward<F>(f));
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
        (void)wParam;
    });
}

void MedHost::notifyInstrWindow(med::InstrWindow, med::InstrMsg, uintptr_t, intptr_t)
{
    OnUi([] { TheApp().dirty = true; });
}

void MedHost::refreshControl(int id)
{
    OnUi([id] { commands::RefreshControl(id); });
}

void MedHost::reinitControl(int id)
{
    OnUi([id] { commands::RefreshControl(id); });
}

std::string MedHost::string(int id)
{
    return strings::Get(id);
}

med::MsgBoxResult MedHost::messageBox(const std::string& text, const std::string& caption, med::MsgBoxButtons buttons)
{
    // MED's MessageBox was modal and synchronous. Until the dialog layer
    // shows one in the window, the text goes to the status bar and the
    // default answer is taken (Yes / OK).
    std::fprintf(stderr, "[%s] %s\n", caption.c_str(), text.c_str());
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
