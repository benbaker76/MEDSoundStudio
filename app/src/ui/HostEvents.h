// libmed's notifications (med::Host, implemented by MedHost) to whoever
// ported the window MED sent them to. MED sent 0x81xx to its main window,
// 0x5xx to the instrument windows, refreshControl to its DialogManager;
// here each part subscribes to what its window handled. Handlers run on
// the UI thread (MedHost queues calls from other threads).
#pragma once

#include <med/Host.h>

#include <cstdint>
#include <functional>

namespace ui {

// OctaMEDWin::onUserMessage (0x4B7960) cases, by message. Several may
// subscribe to one message; all run, in order of subscription, after
// MedHost's own handling (title, instrument combo box, command states).
void OnMainMsg(med::MainMsg msg, std::function<void(uintptr_t wParam, intptr_t lParam)> fn);
// Messages to the sample editor / synth editor / instrument list.
void OnInstrMsg(med::InstrWindow w, std::function<void(med::InstrMsg msg, uintptr_t wParam, intptr_t lParam)> fn);
// WindowList::sendToId (0x4B2200): a message to the window with this id.
void OnWindowMsg(int windowId, std::function<void(uint32_t msg, uintptr_t wParam, intptr_t lParam)> fn);
// DialogManager::refreshControl / reinitControl (0x451E00 / 0x451E80) and
// setSpinPos (0x452010) for one control id: the open dialogs and panels
// that show it re-read it.
void OnRefreshControl(std::function<void(int id, bool reinit)> fn);
void OnSetSpinPos(std::function<void(int id, int pos)> fn);

// The tracker's calls (TrackerWin, g_app+676), set by its port.
struct TrackerHooks {
    std::function<void()> clearSelection;                                  // 0x4AC7A0
    std::function<void(int track0, int line0, int track1, int line1)> invalidateCells;   // 0x4AA430
    std::function<void(int track)> setCurrentTrack;                        // 0x4AA350
    std::function<void(int page)> setCmdPage;                              // 0x4ADDB0
    std::function<void(int line, int track, uint8_t instr)> advanceAfterNoteEntry;   // 0x4AE3B0
};
TrackerHooks& Tracker();

// For MedHost: run the subscribers.
namespace dispatch {
void MainMsg(med::MainMsg msg, uintptr_t wParam, intptr_t lParam);
void InstrMsg(med::InstrWindow w, med::InstrMsg msg, uintptr_t wParam, intptr_t lParam);
void WindowMsg(int windowId, uint32_t msg, uintptr_t wParam, intptr_t lParam);
void RefreshControl(int id, bool reinit);
void SetSpinPos(int id, int pos);
} // namespace dispatch

} // namespace ui
