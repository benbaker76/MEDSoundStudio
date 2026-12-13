// libmed's host (med/Host.h): what MED did to its windows directly, done
// by the program. libmed calls notify / refreshControl / postCommand from
// any thread (the player's from the audio callback): they are queued to the
// UI thread, as MED posted 0x810C / 0x810E when not on its UI thread.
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
    void pushStatus(const std::string& text) override;
    void popStatus() override;
    void showStatusTimed(const std::string& text) override;
    void postCommand(int commandId) override;
};
