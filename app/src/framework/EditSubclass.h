// MED's edit subclass (EditSubclass::wndProc 0x44EC70, install 0x44EE70)
// on an edit control that is part of one of MED's own GL-drawn controls
// (NoteAndFreqClass's frequency field): Enter and Tab commit (0x810A to
// the notify target, Tab also moves the focus on), Esc reverts (0x810B),
// losing the focus commits, unless the commit came from Enter / Tab
// (g_suppressEditKillFocusNotify). WM_GETDLGCODE 0x8D: the edit wants
// every key, so Enter / Esc never reach the dialog.
//
// The edits of the generated dialogs get the same behaviour in Slint
// (app/ui/dlgedit.slint, DlgEdit; ui::Dialog::SetEditSubclassed).
//
// This is the edit itself as well (Win32's "edit" class): one line, ES_NUMBER
// optional, the caret at the end, Backspace.
#pragma once

#include "editor/GlWidget.h"

#include <functional>
#include <string>

namespace framework {

class EditSubclass {
public:
    static constexpr uint32_t Commit = 0x810A, Revert = 0x810B;

    // install (0x44EE70): `notify` gets 0x810A / 0x810B (MED sent them to
    // the notify target with the edit's id).
    explicit EditSubclass(std::function<void(uint32_t msg)> notify) : notify_(std::move(notify)) {}

    void SetText(const std::string& t) { text_ = t; }
    const std::string& Text() const { return text_; }
    void SetNumber(bool on) { number_ = on; }   // ES_NUMBER
    void SetLimit(size_t n) { limit_ = n; }     // EM_LIMITTEXT

    // WM_KEYDOWN / WM_CHAR (0x44EC70). False: not the edit's (Tab, after
    // its commit, so the focus can move on).
    bool KeyDown(const editor::Key& k);
    // WM_KILLFOCUS.
    void FocusLost();
    void FocusGained() { focused_ = true; }
    bool Focused() const { return focused_; }

    void Paint(editor::Canvas& c, float x, float y, float w, float h, bool enabled);

private:
    std::function<void(uint32_t)> notify_;
    std::string text_;
    bool number_ = false;
    size_t limit_ = 0;
    bool focused_ = false;
    bool suppress_ = false;   // g_suppressEditKillFocusNotify (DC13E4)
};

} // namespace framework
