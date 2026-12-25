// libmed's host (med/Host.h): what MED did to its windows directly, done
// by the program. libmed calls notify / refreshControl / postCommand from
// any thread (the player's from the audio callback): they are queued to the
// UI thread, as MED posted 0x810C / 0x810E when not on its UI thread.
// What MED's windows did with them is done by their ports, which subscribe
// through ui/HostEvents.h.
#pragma once

#include <med/Host.h>

class MedHost : public med::Host {
public:
    void notify(med::MainMsg msg, uintptr_t wParam, intptr_t lParam) override;
    void notifyInstrWindow(med::InstrWindow w, med::InstrMsg msg, uintptr_t wParam, intptr_t lParam) override;
    void refreshControl(int id) override;
    void reinitControl(int id) override;
    std::string string(int id) override;
    med::MsgBoxResult messageBox(const std::string& text, const std::string& caption,
                                 med::MsgBoxButtons buttons) override;
    void log(const std::string& text) override;
    std::string deviceErrorText(med::DeviceErrorKind kind, int code) override;
    void pushStatus(const std::string& text) override;
    void popStatus() override;
    void showStatusTimed(const std::string& text) override;
    void postCommand(int commandId) override;
    void notifyWindow(int windowId, uint32_t msg, uintptr_t wParam, intptr_t lParam) override;
    void setSpinPos(int id, int pos) override;
    void clearSelection() override;
    void invalidateCells(int track0, int line0, int track1, int line1) override;
    void setCurrentTrack(int track) override;
    void setCmdPage(int page) override;
    void advanceAfterNoteEntry(int line, int track, uint8_t instr) override;
};
