#include "framework/NoteButton.h"

#include "framework/Keyboard.h"
#include "framework/WinLook.h"
#include "ui/Startup.h"

namespace framework {

void NoteButton::SetNote(uint8_t note)
{
    note_ = note;   // the text follows in Paint (SetWindowText(noteName))
    Invalidate();
}

void NoteButton::notify()
{
    if (changed)
        changed();
    else
        NotifyParent(0);   // SendMessage(parent, WM_COMMAND, GetDlgCtrlID, hwnd)
}

// 0x493C30
intptr_t NoteButton::Message(uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    (void)wParam;
    if (msg == SetNoteMsg) {
        SetNote(uint8_t(lParam));
        return 0;
    }
    if (msg == GetNoteMsg) {
        if (lParam)
            *reinterpret_cast<uint8_t*>(lParam) = note_;
        return 0;
    }
    return 0;
}

// WM_KEYDOWN (0x493C30; the inner button's 0x493BC0 forwarded it here)
bool NoteButton::KeyDown(const editor::Key& k)
{
    if (!Enabled())
        return false;
    // BM_GETSTATE & BST_PUSHED: only while the button is held down; else
    // the key goes to the parent (here: not used, it bubbles to the dialog)
    if (!pressed_)
        return false;
    if (editor::keys::VirtualKey(k) == 0x2E) {   // VK_DELETE
        SetNote(0);
        notify();
        return true;
    }
    const uint8_t n = KeyToNote(editor::keys::ScanCode(k), k.shift);
    if (uint8_t(n - 1) <= 0x47) {   // 1..72
        SetNote(n);
        notify();
        return true;
    }
    return false;   // DefWindowProc
}

void NoteButton::SetPressed(bool on)
{
    if (pressed_ != on) {
        pressed_ = on;
        Invalidate();
    }
}

void NoteButton::MouseEvent(const editor::Mouse& m)
{
    if (!Enabled() || m.button != editor::Mouse::Button::Left)
        return;
    if (m.kind == editor::Mouse::Kind::Down || m.kind == editor::Mouse::Kind::DoubleClick)
        SetPressed(true);
    else if (m.kind == editor::Mouse::Kind::Up)
        SetPressed(false);
}

void NoteButton::Focus(bool gained)
{
    // the subclass (0x493BC0) swallowed WM_SETFOCUS / WM_KILLFOCUS: no focus
    // rectangle; a button losing the focus is no longer held
    if (!gained)
        SetPressed(false);
}

void NoteButton::PaintIn(editor::Canvas& c, float x, float y, float w, float h)
{
    DrawButton(c, x, y, w, h, "", pressed_, Enabled(), false);
    const WinColors k = Colors();
    const std::string t = NoteName(note_);
    const float tw = c.CellWidth(kDialogEm) * float(Columns(t));
    DrawNoteText(c, t, x + (w - tw) / 2 + (pressed_ ? 1 : 0), y + (h - c.CellHeight(kDialogEm)) / 2 + (pressed_ ? 1 : 0),
                 Enabled() ? k.text : k.disabledText, kDialogEm);
}

void NoteButton::Paint(editor::Canvas& c)
{
    PaintIn(c, 0, 0, c.Width(), c.Height());
}

// 0x493E90 NoteButton::registerClass
MED_UI_STARTUP(10)
{
    ui::RegisterCustomClass("NoteButtonClass", [] { return std::make_unique<NoteButton>(); });
}

} // namespace framework
