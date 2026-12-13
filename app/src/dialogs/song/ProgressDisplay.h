// ProgressDisplay (0x4907F0..) and its dialog ProgrDlg (vftable B5F200,
// MED's DIALOG 135, modeless, no caption): a text (1183), a progress bar
// (1184), "%ld %% Completed" (391, 1185) and Abort. Sample operations
// created one, called update(percent) in their loops (true: aborted) and
// close() at the end.
//
// MED's update pumped the dialog's messages (PeekMessage / Dispatch); the
// Slint event loop cannot be run from inside a handler, so a caller has to
// work in steps (or on a thread, calling from the UI thread) for the
// dialog to repaint and Abort to arrive.
#pragma once

#include "dialogs/Dialog.h"

#include <memory>
#include <string>

namespace song {

class ProgressDisplay {
public:
    // 0x4907F0: the dialog shown, text 1183, 0 %.
    explicit ProgressDisplay(const std::string& text = {});
    ~ProgressDisplay();
    ProgressDisplay(const ProgressDisplay&) = delete;
    ProgressDisplay& operator=(const ProgressDisplay&) = delete;

    void SetText(const std::string& s);   // 0x490660
    void SetPercent(unsigned pct);        // 0x490680
    // 0x490700: true when aborted; the percentage shown when it changed.
    bool Update(unsigned pct);
    // 0x490640: the dialog ended unless aborted.
    void Close();
    bool Cancelled() const { return *cancelled_; }

private:
    class ProgrDlg;
    ProgrDlg* dlg_ = nullptr;                              // +0
    unsigned percent_ = 0;                                 // +4
    std::shared_ptr<bool> cancelled_ = std::make_shared<bool>(false);   // +8
};

} // namespace song
