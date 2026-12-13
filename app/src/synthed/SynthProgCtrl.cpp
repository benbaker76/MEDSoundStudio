#include "synthed/SynthProgCtrl.h"

#include "synthed/SynthEdDlg.h"
#include "synthed/SysColors.h"

#include <med/Host.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace synthed {

namespace {

// off_D58690 / off_D58620: {mnemonic, command} up to END (255).
struct CmdName {
    const char* name;
    int code;
};
const CmdName g_synthVolCmdNames[] = {{"SPD", 0xF0}, {"WAI", 0xF1}, {"CHD", 0xF2}, {"CHU", 0xF3},
                                      {"EN1", 0xF4}, {"EN2", 0xF5}, {"EST", 0xF6}, {"JWS", 0xFA},
                                      {"HLT", 0xFB}, {"JMP", 0xFE}, {"END", 0xFF}};
const CmdName g_synthWfCmdNames[] = {{"SPD", 0xF0}, {"WAI", 0xF1}, {"CHD", 0xF2}, {"CHU", 0xF3},
                                     {"VBD", 0xF4}, {"VBS", 0xF5}, {"RES", 0xF6}, {"VWF", 0xF7},
                                     {"JVS", 0xFA}, {"HLT", 0xFB}, {"ARP", 0xFC}, {"ARE", 0xFD},
                                     {"JMP", 0xFE}, {"END", 0xFF}};
// byte_D586E8: per column, how many lines before a table's end cannot be
// typed into (a value can't overwrite the END line).
const uint8_t g_synthProgColumnAdj[7] = {0, 1, 1, 0, 0, 1, 1};

// The paint loop's lookup: "???" for a command with no mnemonic.
template <size_t N>
const char* CmdMnemonic(const CmdName (&names)[N], int code)
{
    for (const CmdName& n : names) {
        if (n.code == code)
            return n.name;
        if (n.code == 255)
            break;
    }
    return "???";
}

constexpr float kBar = 16;   // the scroll bar's width (SM_CXVSCROLL)

} // namespace

// 0x4A4780 (and WM_CREATE: lines from the window's height, caret column 0)
SynthProgCtrl::SynthProgCtrl() = default;

void SynthProgCtrl::notifyParent(uint32_t msg)
{
    if (auto* dlg = dynamic_cast<SynthEdDlg*>(Owner()))
        dlg->OnUserMessage(msg, Id(), 0);
}

// 0x4A47B0
void SynthProgCtrl::dump() const
{
    med::debugTrace("Prog_Int: progLine = %d, dStartLine = %d, numLines = %d %s\n", progLine_, startLine_,
                    numLines_, loaded_ ? "enabled" : "disabled");
    med::debugTrace("        voltab: ");
    for (int i = 0; i < volLen_ && i < 128; ++i)
        med::debugTrace("%2.2x ", vol_[size_t(i)]);
    med::debugTrace("\n        Wftab: ");
    for (int j = 0; j < wfLen_ && j < 128; ++j)
        med::debugTrace("%2.2x ", wf_[size_t(j)]);
    med::debugTrace("\n");
}

// 0x4A4870
void SynthProgCtrl::cursorDown()
{
    if (progLine_ >= numLines_ - 1) {
        if (startLine_ < 128 - numLines_)
            startLine_++;
    } else {
        ++progLine_;
    }
}

// 0x4A48A0: SetScrollPos(SB_VERT): the bar is drawn from startLine_.
void SynthProgCtrl::updateScrollPos()
{
    Invalidate();
}

// 0x4A48C0: SetCaretPos: the caret is drawn at (column + 7, progLine).
void SynthProgCtrl::updateCaret()
{
    Invalidate();
}

// 0x4A4950: between the previous waveform number and the one at the caret,
// inserts the waveform numbers in between (a "transfer" from one to the
// other), as far as the table has room.
void SynthProgCtrl::fillJumpGap()
{
    const int line = progLine_ + startLine_;
    int8_t dir = -1;
    if (column_ > 3 && line > 0 && line < wfLen_) {
        int8_t cur = int8_t(wf_[size_t(line)]);
        if (cur >= 0) {
            const int8_t prev = int8_t(wf_[size_t(line - 1)]);
            if (prev >= 0) {
                int8_t gap;
                if (prev <= cur) {
                    gap = int8_t(cur - prev);
                } else {
                    gap = int8_t(prev - cur);
                    dir = 1;
                }
                if (wfLen_ + gap <= 129) {
                    for (int8_t n = int8_t(gap - 1); n > 0; --n) {
                        med::SynthTable::insertAt(wf_, line, wfLen_++);
                        cur = int8_t(cur + dir);
                        wf_[size_t(line)] = uint8_t(cur);
                    }
                }
            }
        }
    }
}

// 0x4A4A50: a line in the volume table (columns 0..2) or the waveform table
// (4..6) at the caret; the other table's cross jumps (0xFA) into it follow.
void SynthProgCtrl::insertLine()
{
    const int line = progLine_ + startLine_;
    if (column_ < 3) {
        if (volLen_ < 128 && line < volLen_) {
            med::SynthTable::insertAt(vol_, line, volLen_++);
            for (int i = 0; i < wfLen_ && i + 1 < 128; ++i) {
                if (wf_[size_t(i)] == 0xFA) {
                    const uint8_t t = wf_[size_t(i + 1)];
                    if (t >= line && t < 0x7F)
                        wf_[size_t(i + 1)] = uint8_t(t + 1);
                }
            }
            return;
        }
    }
    if (column_ > 3) {
        if (wfLen_ < 128 && line < wfLen_) {
            med::SynthTable::insertAt(wf_, line, wfLen_++);
            for (int j = 0; j < volLen_ && j + 1 < 128; ++j) {
                if (vol_[size_t(j)] == 0xFA) {
                    const uint8_t t = vol_[size_t(j + 1)];
                    if (t >= line && t < 0x7F)
                        vol_[size_t(j + 1)] = uint8_t(t + 1);
                }
            }
        }
    }
}

// 0x4A4B30: the line at the caret out of its table (never the last one).
void SynthProgCtrl::deleteLine()
{
    const int line = progLine_ + startLine_;
    if (column_ < 3) {
        if (volLen_ > 1 && line < volLen_ - 1) {
            med::SynthTable::deleteAt(vol_, line, volLen_--);
            for (int i = 0; i < wfLen_ && i + 1 < 128; ++i) {
                if (wf_[size_t(i)] == 0xFA) {
                    const uint8_t t = wf_[size_t(i + 1)];
                    if (t >= line && t < 0x7F)
                        wf_[size_t(i + 1)] = uint8_t(t - 1);
                }
            }
            return;
        }
    }
    if (column_ > 3) {
        if (wfLen_ > 1 && line < wfLen_ - 1) {
            med::SynthTable::deleteAt(wf_, line, wfLen_--);
            for (int j = 0; j < volLen_ && j + 1 < 128; ++j) {
                if (vol_[size_t(j)] == 0xFA) {
                    const uint8_t t = vol_[size_t(j + 1)];
                    if (t >= line && t < 0x7F)
                        vol_[size_t(j + 1)] = uint8_t(t - 1);
                }
            }
        }
    }
}

SynthProgCtrl::Bar SynthProgCtrl::bar() const
{
    Bar b{};
    b.x = Width() - 1 - kBar;
    b.top = 1;
    b.bottom = Height() - 1;
    b.arrow = std::min(kBar, (b.bottom - b.top) / 2);
    const float track = b.bottom - b.top - 2 * b.arrow;
    const int range = 128 - numLines_;   // nMax 127, nPage numLines
    b.thumbLen = numLines_ > 0 ? std::max(8.0f, track * float(std::min(numLines_, 128)) / 128.0f) : track;
    b.thumbLen = std::min(b.thumbLen, track);
    b.thumbTop = b.top + b.arrow +
                 (range > 0 ? (track - b.thumbLen) * float(std::clamp(startLine_, 0, range)) / float(range) : 0);
    return b;
}

void SynthProgCtrl::Paint(editor::Canvas& c)
{
    paint(c);
}

// 0x4A6850 (WM_PAINT). The client edge, the scroll bar and the caret were
// Windows' to draw; they are drawn here.
void SynthProgCtrl::paint(editor::Canvas& c)
{
    const uint32_t window = SysColor(COLOR_WINDOW), text = SysColor(COLOR_WINDOWTEXT);
    const Bar b = bar();
    const float textW = b.x - 1;

    // the font: MED's (the tracker's), as large as fits 14 columns
    float em = editor::Canvas::TextSize();
    if (c.CellWidth(em) * 14 > textW && textW > 0)
        em *= textW / (c.CellWidth(em) * 14);
    cellW_ = c.CellWidth(em);
    cellH_ = c.CellHeight(em);
    numLines_ = cellH_ > 0 ? int((Height() - 2) / cellH_) : 0;   // WM_CREATE: client height / font height

    c.Fill(0, 0, c.Width(), c.Height(), window);
    c.Frame(0, 0, c.Width(), c.Height(), SysColor(Enabled() ? COLOR_GRAYTEXT : COLOR_BTNFACE));

    std::string caretRow;
    if (loaded_) {
        c.Flush();
        c.PushClip(1, 1, textW, Height() - 2);
        for (int v5 = startLine_; v5 < startLine_ + numLines_ + 1; ++v5) {
            char vbuf[4] = "   ", wbuf[4] = "   ";
            const char* v6 = "   ";
            const char* v7 = "   ";
            if (v5 < volLen_ && v5 < 128) {
                const uint8_t v = vol_[size_t(v5)];
                if (v >= 0x80) {
                    v6 = CmdMnemonic(g_synthVolCmdNames, v);
                } else {
                    std::snprintf(vbuf, sizeof vbuf, " %02lX", static_cast<unsigned long>(v));
                    v6 = vbuf;
                }
            }
            if (v5 < wfLen_ && v5 < 128) {
                const uint8_t w = wf_[size_t(v5)];
                if (w >= 0x80) {
                    v7 = CmdMnemonic(g_synthWfCmdNames, w);
                } else {
                    std::snprintf(wbuf, sizeof wbuf, " %02lX", static_cast<unsigned long>(w));
                    v7 = wbuf;
                }
            }
            std::string row(14, ' ');
            if (v5 <= 127) {
                char s[32];
                std::snprintf(s, sizeof s, "%03ld %02lX %s %s", long(v5), static_cast<unsigned long>(v5), v6, v7);
                row = std::string(s).substr(0, 14);
                row.resize(14, ' ');
            }
            if (v5 - startLine_ == progLine_)
                caretRow = row;
            c.Text(row, 1, 1 + cellH_ * float(v5 - startLine_), text, em);
        }
        c.Flush();
        c.PopClip();
    }

    // the caret (CreateCaret: a solid cell, inverting what is under it)
    if (HasFocus() && column_ + 7 < 14) {
        const float cx = 1 + cellW_ * float(column_ + 7), cy = 1 + float(progLine_) * cellH_;
        c.Fill(cx, cy, cellW_, cellH_, text);
        if (!caretRow.empty()) {
            const char ch = caretRow[size_t(column_ + 7)];
            if (ch != ' ')
                c.Text(std::string(1, ch), cx, cy, window, em);
        }
    }

    // the scroll bar (SB_VERT, range 0..127, a page of numLines)
    const uint32_t face = SysColor(COLOR_BTNFACE), arrows = Enabled() ? text : SysColor(COLOR_GRAYTEXT);
    c.Fill(b.x, b.top, kBar, b.bottom - b.top, face);
    c.Fill(b.x, b.top, 1, b.bottom - b.top, SysColor(COLOR_GRAYTEXT));
    const float cxm = b.x + kBar / 2;
    for (int i = 0; i < 4; i++) {   // the arrows
        const float w = float(i);
        c.Fill(cxm - w, b.top + b.arrow / 2 - 2 + w, 2 * w + 1, 1, arrows);
        c.Fill(cxm - w, b.bottom - b.arrow / 2 + 2 - w, 2 * w + 1, 1, arrows);
    }
    c.Fill(b.x + 3, b.thumbTop + 1, kBar - 5, b.thumbLen - 2, SysColor(COLOR_GRAYTEXT));
}

// 0x4A6B10
void SynthProgCtrl::redraw()
{
    dump();
    Invalidate();
}

// 0x4A6B40 (WM_CHAR): in the command columns (0, 4) a letter inserts a
// command, and an argument line unless the command has none; in the digit
// columns (1 / 5 the high, 2 / 6 the low nibble) hex digits set the value.
void SynthProgCtrl::onChar(char ch)
{
    const int col = column_;
    const int line = startLine_ + progLine_;
    if (col < 3 && line >= volLen_ - g_synthProgColumnAdj[col])
        return;
    if (col > 3 && line >= wfLen_ - g_synthProgColumnAdj[col])
        return;
    if (line < 0 || line > 127)
        return;
    uint8_t* p = col >= 3 ? &wf_[size_t(line)] : &vol_[size_t(line)];
    auto insertCommand = [&](uint8_t cmd, bool argument) {
        insertLine();
        *p = cmd;
        cursorDown();
        if (argument) {
            insertLine();
            ++column_;
        }
    };
    switch (col) {
    case 0:
        switch (ch) {
        case 'E': insertCommand(0xF5, true); break;    // EN2
        case 'J': insertCommand(0xFA, true); break;    // JWS
        case 'S': insertCommand(0xF6, false); break;   // EST
        case 'd': insertCommand(0xF2, true); break;    // CHD
        case 'e': insertCommand(0xF4, true); break;    // EN1
        case 'h': insertCommand(0xFB, false); break;   // HLT
        case 'j': insertCommand(0xFE, true); break;    // JMP
        case 's': insertCommand(0xF0, true); break;    // SPD
        case 'u': insertCommand(0xF3, true); break;    // CHU
        case 'w': insertCommand(0xF1, true); break;    // WAI
        default: break;
        }
        break;
    case 1:
    case 5:
        if (*p < 0x80 && uint8_t(ch - '0') <= 7u) {
            *p = uint8_t((ch << 4) | (*p & 0xF));
            ++column_;
        }
        break;
    case 2:
    case 6:
        if (*p < 0x80 && ((ch >= '0' && ch <= '9') || uint8_t(ch - 'a') <= 5u)) {
            const uint8_t nib = uint8_t(ch - '0') > 9u ? uint8_t(ch - 87) : uint8_t(ch - '0');
            *p = uint8_t(nib | (*p & 0xF0));
            cursorDown();
            // back to the high digit, or to the command column on a command line
            if (p[1] <= 0x7F)
                --column_;
            else
                column_ -= 2;
        }
        break;
    case 4:
        switch (ch) {
        case 'J': insertCommand(0xFA, true); break;    // JVS
        case 'V': insertCommand(0xF5, true); break;    // VBS
        case 'W': insertCommand(0xF7, true); break;    // VWF
        case 'a': insertCommand(0xFC, true); break;    // ARP
        case 'd': insertCommand(0xF2, true); break;    // CHD
        case 'e': insertCommand(0xFD, false); break;   // ARE
        case 'h': insertCommand(0xFB, false); break;   // HLT
        case 'j': insertCommand(0xFE, true); break;    // JMP
        case 'r': insertCommand(0xF6, false); break;   // RES
        case 's': insertCommand(0xF0, true); break;    // SPD
        case 'u': insertCommand(0xF3, true); break;    // CHU
        case 'v': insertCommand(0xF4, true); break;    // VBD
        case 'w': insertCommand(0xF1, true); break;    // WAI
        default: break;
        }
        break;
    default:
        break;
    }
    redraw();
    updateCaret();
    updateScrollPos();
}

void SynthProgCtrl::vScroll(int code, int pos)
{
    switch (code) {
    case 0:   // SB_LINEUP
        if (startLine_)
            startLine_--;
        break;
    case 1:   // SB_LINEDOWN
        if (startLine_ < 128 - numLines_)
            startLine_++;
        break;
    case 2:   // SB_PAGEUP
        startLine_ = std::max(0, startLine_ - numLines_);
        break;
    case 3:   // SB_PAGEDOWN
        startLine_ = std::min(128 - numLines_, startLine_ + numLines_);
        break;
    case 4:   // SB_THUMBPOSITION
    case 5:   // SB_THUMBTRACK
        startLine_ = pos;
        break;
    default:
        break;
    }
    redraw();
    updateScrollPos();
    updateCaret();
}

void SynthProgCtrl::tookFocus()
{
    if (!HasFocus())
        notifyParent(0x507);
}

// WM_KEYDOWN in 0x4A6E50
bool SynthProgCtrl::VirtualKeyDown(int vk)
{
    switch (vk) {
    case 0x0D:   // VK_RETURN
        insertLine();
        redraw();
        tookFocus();
        return true;
    case 0x1B:   // VK_ESCAPE: SetFocus(GetParent(hwnd)), which takes the tables
        notifyParent(0x507);
        return true;
    case 0x25:   // VK_LEFT (column 3, between the tables, is skipped)
        if (column_ == 4)
            column_ = 2;
        else if (column_)
            column_--;
        else
            column_ = 6;
        updateCaret();
        return true;
    case 0x26:   // VK_UP
        if (progLine_ > 0) {
            --progLine_;
            updateCaret();
            return true;
        }
        if (startLine_ > 0)
            vScroll(5, startLine_ - 1);
        return true;
    case 0x27:   // VK_RIGHT
        if (column_ == 2)
            column_ = 4;
        else if (column_ < 6)
            column_++;
        else
            column_ = 0;
        updateCaret();
        return true;
    case 0x28:   // VK_DOWN
        if (progLine_ < numLines_ - 1) {
            ++progLine_;
            updateCaret();
            return true;
        }
        if (startLine_ < 128 - numLines_)
            vScroll(5, startLine_ + 1);
        return true;
    case 0x2E:   // VK_DELETE
        deleteLine();
        redraw();
        tookFocus();
        return true;
    default:
        return false;
    }
}

bool SynthProgCtrl::KeyDown(const editor::Key& k)
{
    if (VirtualKeyDown(editor::keys::VirtualKey(k)))
        return true;
    // WM_CHAR
    if (k.text.size() == 1 && uint8_t(k.text[0]) >= 0x20 && uint8_t(k.text[0]) < 0x7F && !k.control && !k.alt) {
        if (loaded_)
            onChar(k.text[0]);
        return true;
    }
    return false;
}

// WM_LBUTTONDOWN (the focus: the GlArea takes it) and the scroll bar.
void SynthProgCtrl::MouseEvent(const editor::Mouse& m)
{
    using K = editor::Mouse::Kind;
    const Bar b = bar();
    if (m.kind == K::Move) {
        if (dragOffset_ >= 0) {
            const float track = b.bottom - b.top - 2 * b.arrow - b.thumbLen;
            const int range = 128 - numLines_;
            if (track > 0 && range > 0) {
                const float t = (m.y - float(dragOffset_) - (b.top + b.arrow)) / track;
                vScroll(5, std::clamp(int(std::lround(t * float(range))), 0, range));
            }
        }
        return;
    }
    if (m.kind == K::Up) {
        if (dragOffset_ >= 0)
            vScroll(4, startLine_);
        dragOffset_ = -1;
        return;
    }
    if (m.button != editor::Mouse::Button::Left || m.x < b.x)
        return;
    if (m.y < b.top + b.arrow)
        vScroll(0, 0);
    else if (m.y >= b.bottom - b.arrow)
        vScroll(1, 0);
    else if (m.y < b.thumbTop)
        vScroll(2, 0);
    else if (m.y >= b.thumbTop + b.thumbLen)
        vScroll(3, 0);
    else
        dragOffset_ = int(m.y - b.thumbTop);
}

// The wheel scrolls a line at a time (Windows' default for a window with
// a scroll bar and no WM_MOUSEWHEEL handler would have done nothing).
bool SynthProgCtrl::Wheel(float dx, float dy, const editor::Mouse& at)
{
    (void)dx;
    (void)at;
    if (dy > 0)
        vScroll(1, 0);
    else if (dy < 0)
        vScroll(0, 0);
    return true;
}

// WM_SETFOCUS (the caret) / WM_KILLFOCUS (0x507: the tables go back into
// the sound).
void SynthProgCtrl::Focus(bool gained)
{
    if (gained) {
        updateCaret();
    } else {
        Invalidate();
        notifyParent(0x507);
    }
}

// 0x500 in 0x4A6E50
void SynthProgCtrl::SetVolTable(int len, const uint8_t* table)
{
    volLen_ = len;
    if (!table) {
        loaded_ = false;
        redraw();
        return;
    }
    std::copy(table, table + 128, vol_.begin());
    loaded_ = true;
    redraw();
}

// 0x501 in 0x4A6E50
void SynthProgCtrl::SetWfTable(int len, const uint8_t* table)
{
    wfLen_ = len;
    if (!table) {
        loaded_ = false;
        redraw();
        return;
    }
    std::copy(table, table + 128, wf_.begin());
    loaded_ = true;
    redraw();
}

// 0x502 in 0x4A6E50
void SynthProgCtrl::FillGap()
{
    fillJumpGap();
    redraw();
    tookFocus();
}

// 0x503 in 0x4A6E50
void SynthProgCtrl::GetVolTable(int* len, const uint8_t** table) const
{
    *len = volLen_;
    *table = vol_.data();
}

// 0x504 in 0x4A6E50
void SynthProgCtrl::GetWfTable(int* len, const uint8_t** table) const
{
    *len = wfLen_;
    *table = wf_.data();
}

} // namespace synthed
