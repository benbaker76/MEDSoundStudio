#include "dialogs/settings/HexEdit.h"

#include "dialogs/settings/BoundDialog.h"

#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/MidiSysexMsg.h>
#include <med/Song.h>

#include <algorithm>
#include <cstdio>

namespace settings {

namespace {

// The font cell of the byte view (MED: the system fixed font).
constexpr float kEm = 13;

// D59EA0 g_midiStatusLength: a short message's length by its status byte.
int statusLength(uint8_t s)
{
    if (s < 64) return 3;
    if (s < 96) return 2;
    if (s < 112) return 3;
    if (s < 114) return 0;
    if (s == 114) return 3;
    if (s == 115) return 2;
    if (s < 118) return 0;
    if (s < 128) return 1;
    if (s < 192) return 3;
    if (s < 224) return 2;
    if (s < 240) return 3;
    if (s < 242) return 0;
    if (s == 242) return 3;
    if (s == 243) return 2;
    if (s < 246) return 0;
    return 1;
}

// D5A2A0 bit 0: real-time messages the capture leaves out (F8 clock,
// FA start, FC stop, FE active sensing).
bool skipped(uint8_t s)
{
    return s == 0xF8 || s == 0xFA || s == 0xFC || s == 0xFE;
}

int dumpSize(const med::MidiDump* d)
{
    return d ? int(d->data.size()) : 0;
}

HexEdit_Int* openEditor()
{
    ui::Dialog* d = ui::OpenDialog(173);
    return d ? d->Custom<HexEdit_Int>(1471) : nullptr;
}

} // namespace

med::MidiDump* midiMsgEd_currentDump()
{
    med::Song* song = med::app().curSong.get();
    med::SubSong* ss = song ? song->curSubSong : nullptr;
    if (!ss || ss->curMidiDump < 0 || size_t(ss->curMidiDump) >= ss->midiDumps.size())
        return nullptr;
    return ss->midiDumps[size_t(ss->curMidiDump)].get();
}

HexEdit_Int::HexEdit_Int()
{
    // HexEdit_Int::MidiSink: MED posted 0x502 / 0x503 to the window from the
    // MIDI-in thread; the editor is looked up again on the UI thread.
    sink_.shortMsg = [](uint32_t msg) {
        slint::invoke_from_event_loop([msg] {
            if (HexEdit_Int* h = openEditor())
                h->CapturedShort(msg);
        });
    };
    sink_.sysex = [](const uint8_t* data, size_t size) {
        std::vector<uint8_t> copy(data, data + size);
        slint::invoke_from_event_loop([copy = std::move(copy)] {
            if (HexEdit_Int* h = openEditor())
                h->CapturedSysex(copy);
        });
    };
}

HexEdit_Int::~HexEdit_Int()
{
    if (capturing_ && med::app().midiIn)
        med::app().midiIn->popSink();
}

void HexEdit_Int::recalcLayout()
{
    cols_ = int(Width() / cw_);
    rows_ = int(Height() / ch_);
    bytesPerRow_ = (cols_ - 7) / 3;
}

void HexEdit_Int::updateCaret()
{
    const med::MidiDump* d = midiMsgEd_currentDump();
    if (!bytesPerRow_ || !d)
        return;
    const int size = dumpSize(d);
    if (cursor_ >= size && size)
        cursor_ = size - 1;
    if (cursor_ < 0)
        cursor_ = 0;
    // SetCaretPos while focused: drawn by Paint
    Invalidate();
}

void HexEdit_Int::updateScrollBar()
{
    const med::MidiDump* d = midiMsgEd_currentDump();
    scrollMax_ = d && bytesPerRow_ ? dumpSize(d) / bytesPerRow_ : 0;
    scrollPage_ = rows_;
    scrollPos_ = bytesPerRow_ ? top_ / bytesPerRow_ : 0;
}

void HexEdit_Int::Refresh()
{
    Invalidate();
    updateScrollBar();
    updateCaret();
}

void HexEdit_Int::Resized(float, float)
{
    // WM_SIZE
    recalcLayout();
    updateCaret();
    updateScrollBar();
}

// 0x4A9020 HexEdit_Int::paint
void HexEdit_Int::Paint(editor::Canvas& c)
{
    const WinPalette p = Palette();
    c.Fill(0, 0, c.Width(), c.Height(), p.window);
    const float cw = c.CellWidth(kEm), ch = c.CellHeight(kEm);
    if (cw != cw_ || ch != ch_) {
        cw_ = cw;
        ch_ = ch;
        recalcLayout();
        updateScrollBar();
    }
    const med::MidiDump* d = midiMsgEd_currentDump();
    const int size = dumpSize(d);
    if (d && bytesPerRow_ > 0) {
        // the last row may not start past the end
        int maxTop = size - bytesPerRow_ * (rows_ - 1) - size % bytesPerRow_;
        if (maxTop < 0)
            maxTop = 0;
        if (top_ > maxTop) {
            top_ = maxTop;
            Invalidate();
        }
    }
    const uint32_t text = Enabled() ? p.text : p.disabledText;
    int b = top_;
    for (float y = 0; y < c.Height(); y += ch) {
        char buf[16];
        if (d && b < size) {
            std::snprintf(buf, sizeof buf, "%06lX:", static_cast<unsigned long>(b));
            c.Text(buf, 0, y, text, kEm);
        }
        float x = 7 * cw;
        for (int k = 0; k < bytesPerRow_; k++, b++, x += 3 * cw) {
            if (d && b < size) {
                std::snprintf(buf, sizeof buf, " %02lX", static_cast<unsigned long>(med::midiSysexByteAt(*d, unsigned(b))));
                c.Text(buf, x, y, text, kEm);
            }
        }
    }
    // the caret (CreateCaret: one cell, shown while focused and there is a message)
    if (caretShown_ && d && bytesPerRow_ > 0 && cursor_ >= top_) {
        const float cx = cw * float(3 * (cursor_ % bytesPerRow_) + (lowNibble_ ? 1 : 0) + 8);
        const float cy = ch * float((cursor_ - top_) / bytesPerRow_);
        if (cy < c.Height()) {
            c.Fill(cx, cy, cw, ch, p.highlight);
            if (cursor_ < size) {
                char digit[4];
                std::snprintf(digit, sizeof digit, "%02X", unsigned(med::midiSysexByteAt(*d, unsigned(cursor_))));
                c.Text(std::string(1, digit[lowNibble_ ? 1 : 0]), cx, cy, p.window, kEm);
            }
        }
    }
    // the scroll bar's thumb (WS_VSCROLL)
    if (scrollMax_ > 0 && scrollPage_ > 0 && scrollMax_ >= scrollPage_) {
        const float h = c.Height();
        const float th = std::max(8.0f, h * float(scrollPage_) / float(scrollMax_ + 1));
        const float ty = (h - th) * float(scrollPos_) / float(std::max(1, scrollMax_ + 1 - scrollPage_));
        c.Fill(c.Width() - 6, std::min(ty, h - th), 5, th, p.fieldBorder);
    }
}

void HexEdit_Int::Focus(bool gained)
{
    // WM_SETFOCUS: CreateCaret + ShowCaret when there is a message; WM_KILLFOCUS: DestroyCaret
    caretShown_ = gained && midiMsgEd_currentDump();
    if (caretShown_)
        updateCaret();
    Invalidate();
}

// WM_VSCROLL
void HexEdit_Int::vscroll(int code, int pos)
{
    if (midiMsgEd_currentDump()) {
        switch (code) {
        case 0: top_ = std::max(0, top_ - bytesPerRow_); break;                    // SB_LINEUP
        case 1: top_ += bytesPerRow_; break;                                         // SB_LINEDOWN
        case 2: top_ = std::max(0, top_ - rows_ * bytesPerRow_); break;              // SB_PAGEUP
        case 3: top_ += rows_ * bytesPerRow_; break;                                 // SB_PAGEDOWN
        case 4: case 5: top_ = bytesPerRow_ * pos; break;                            // SB_THUMB*
        default: break;
        }
    }
    Invalidate();
    updateScrollBar();
    updateCaret();
}

bool HexEdit_Int::Wheel(float, float dy, const editor::Mouse&)
{
    if (dy == 0)
        return false;
    vscroll(dy > 0 ? 1 : 0, 0);
    return true;
}

// WM_LBUTTONDOWN
void HexEdit_Int::MouseEvent(const editor::Mouse& m)
{
    if (m.kind != editor::Mouse::Kind::Down || m.button != editor::Mouse::Button::Left)
        return;
    int col = int(m.x / cw_) - 8;
    if (col >= 0 && col < 3 * bytesPerRow_) {
        lowNibble_ = col % 3 == 1;
        col /= 3;
    }
    cursor_ = col + top_ + bytesPerRow_ * (int(m.y) / int(ch_));
    if (const med::MidiDump* d = midiMsgEd_currentDump()) {
        const int last = dumpSize(d) - 1;
        if (last < cursor_)
            cursor_ = last;
    } else {
        cursor_ = 0;
    }
    if (cursor_ < 0)
        cursor_ = 0;
    updateCaret();
}

// WM_KEYDOWN
bool HexEdit_Int::KeyDown(const editor::Key& k)
{
    const int vk = editor::keys::VirtualKey(k);
    med::MidiDump* d = midiMsgEd_currentDump();
    switch (vk) {
    case 0x09:   // VK_TAB: the next control (the dialog's focus order)
        return false;
    case 0x0D:   // VK_RETURN: a zero byte inserted at the cursor
        if (!d)
            return true;
        d->insertZeros(cursor_, 1);
        Refresh();
        RefreshControl(1464);
        return true;
    case 0x25:   // VK_LEFT
        if (lowNibble_) {
            lowNibble_ = false;
            updateCaret();
            return true;
        }
        if (cursor_ > 0) {
            lowNibble_ = true;
            cursor_--;
        }
        break;
    case 0x26:   // VK_UP
        if (cursor_ < bytesPerRow_)
            return true;
        cursor_ -= bytesPerRow_;
        if (top_ > cursor_) {
            top_ -= bytesPerRow_;
            Refresh();
            return true;
        }
        break;
    case 0x27:   // VK_RIGHT
        if (!lowNibble_) {
            lowNibble_ = true;
            updateCaret();
            return true;
        }
        if (d && cursor_ < dumpSize(d) - 1) {
            lowNibble_ = false;
            cursor_++;
        }
        break;
    case 0x28: {   // VK_DOWN
        if (!d)
            return true;
        if (cursor_ >= dumpSize(d) - bytesPerRow_)
            return true;
        cursor_ += bytesPerRow_;
        if (cursor_ >= top_ + bytesPerRow_ * rows_) {
            top_ += bytesPerRow_;
            Refresh();
            return true;
        }
        break;
    }
    case 0x2E:   // VK_DELETE
        if (!d)
            return true;
        med::midiSysexErase(*d, cursor_, 1);
        if (cursor_ >= dumpSize(d))
            cursor_ = dumpSize(d) - 1;
        if (cursor_ < 0)
            cursor_ = 0;
        Refresh();
        RefreshControl(1464);
        return true;
    default:
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'F')) {
            if (!d)
                return true;
            const uint8_t old = cursor_ < dumpSize(d) ? med::midiSysexByteAt(*d, unsigned(cursor_)) : 0;
            const uint8_t digit = uint8_t(vk - '0' > 9 ? vk - 55 : vk - '0');
            const uint8_t v = lowNibble_ ? uint8_t(digit | (old & 0xF0)) : uint8_t((old & 0x0F) | (digit << 4));
            d->setByte(uint32_t(cursor_), v);
            Invalidate();
            // SendMessage(WM_KEYDOWN, VK_RIGHT)
            editor::Key right;
            right.text = editor::keys::Right;
            KeyDown(right);
            return true;
        }
        return false;
    }
    updateCaret();
    return true;
}

void HexEdit_Int::SetCapture(bool on)
{
    med::MidiIn* in = med::app().midiIn.get();
    if (!in)
        return;
    if (on) {
        capturing_ = true;
        in->pushSink(&sink_);
    } else {
        in->popSink();
        capturing_ = false;
    }
}

void HexEdit_Int::CapturedShort(uint32_t msg)
{
    med::MidiDump* d = midiMsgEd_currentDump();
    if (!d)
        return;
    const uint8_t status = uint8_t(msg);
    if (skipped(status))
        return;
    const uint8_t bytes[4] = {uint8_t(msg), uint8_t(msg >> 8), uint8_t(msg >> 16), uint8_t(msg >> 24)};
    d->append(statusLength(status), bytes);
    Refresh();
    RefreshControl(1464);
}

void HexEdit_Int::CapturedSysex(const std::vector<uint8_t>& data)
{
    med::MidiDump* d = midiMsgEd_currentDump();
    if (!d)
        return;
    d->append(int(data.size()), data.data());
    // "Auto-terminate Capture" (option 2707) at the closing F7. MED tested
    // the byte after the recorded data (lpData[dwBytesRecorded]), which is
    // not part of the message; the last byte is tested here.
    if (med::Config::getValue(med::cfg::MIDIMessageEditorAutoTerminateCapture) && !data.empty() &&
        data.back() == 0xF7) {
        SetCapture(false);
        if (ui::Dialog* dlg = Owner())
            dlg->SetText(1470, med::loadStr(653));
    }
    Refresh();
    RefreshControl(1464);
}

intptr_t HexEdit_Int::Message(uint32_t msg, uintptr_t wParam, intptr_t)
{
    if (msg == 0x500)
        Refresh();
    else if (msg == 0x501)
        SetCapture(wParam != 0);
    return 0;
}

void HexEdit_Int::registerClass()
{
    ui::RegisterCustomClass("HexEditClass", [] { return std::make_unique<HexEdit_Int>(); });
}

MED_UI_STARTUP(30)
{
    HexEdit_Int::registerClass();
}

} // namespace settings
