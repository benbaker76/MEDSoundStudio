#include "MedHost.h"

#include "App.h"
#include "Commands.h"
#include "LangStrings.h"
#include "dialogs/MessageBox.h"
#include "mainwin/OctaMEDWin.h"
#include "mainwin/StatusMsg.h"
#include "ui/HostEvents.h"

#include <med/AppState.h>
#include <med/MidiIn.h>

#include <cstdio>
#include <thread>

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

} // namespace

// OctaMEDWin::onUserMessage (0x4B7960) and the other parts' handlers. A
// text the message points to (ErrorText, LoadSong) is copied: the caller's
// buffer may be gone when the queued call runs.
void MedHost::notify(med::MainMsg msg, uintptr_t wParam, intptr_t lParam)
{
    std::string text;
    const bool hasText = (msg == med::MainMsg::ErrorText || msg == med::MainMsg::LoadSong) && lParam;
    if (hasText)
        text = reinterpret_cast<const char*>(lParam);
    OnUi([msg, wParam, lParam, hasText, text] {
        mainwin::OctaMEDWin::SendMain(msg, wParam, hasText ? reinterpret_cast<intptr_t>(text.c_str()) : lParam);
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
    NowOrOnUi([text] { mainwin::StatusMsg::Push(text); });
}

void MedHost::popStatus()
{
    NowOrOnUi([] { mainwin::StatusMsg::Pop(); });
}

void MedHost::showStatusTimed(const std::string& text)
{
    NowOrOnUi([text] { mainwin::StatusMsg::ShowTimed(text); });
}

void MedHost::postCommand(int commandId)
{
    OnUi([commandId] { commands::Run(commandId); });
}

// MED asked WinMM (midiInGetErrorText). The MIDI input's one error here is
// that its port did not open: say why. The ports are listed once, at the
// start.
std::string MedHost::deviceErrorText(med::DeviceErrorKind kind, int /*code*/)
{
    if (kind != med::DeviceErrorKind::MidiIn)
        return {};
    const med::MidiIn* in = med::app().midiIn.get();
#ifdef __EMSCRIPTEN__
    if (!in || in->numDevs == 0)
        return "No MIDI input was found. Connect the device, allow this page to use MIDI, then reload it.";
#else
    if (!in || in->numDevs == 0)
        return "No MIDI input was found. Connect the device (or start the program that provides the port), "
               "then restart MED SoundStudio.";
#endif
    return "The MIDI input port could not be opened. It may be in use by another program, or have been "
           "disconnected. The port is chosen in MIDI > MIDI settings.";
}
