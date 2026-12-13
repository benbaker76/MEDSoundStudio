#include "tracker/TrackDataWin.h"

#include "editor/TrackerView.h"
#include "tracker/NoteEntry.h"
#include "ui/PopupMenu.h"

#include <med/AppState.h>
#include <med/BlockEdit.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/Player.h>
#include <med/Song.h>

#include <cstdio>
#include <cstring>

namespace tracker {

namespace {

// byte_B60938: an empty cell as drawCellText receives it, and unk_B60928
// what it draws instead.
constexpr const char kEmptyCell[] = "\xB7\xB7\xB7  0000000";
constexpr const char kEmptyCellDots[] = "\xB7\xB7\xB7  \xB7\xB7\xB7\xB7\xB7\xB7\xB7";
// unk_B60948: a note-less cell with an instrument.
constexpr const char kInstrOnly[] = "-|-";

constexpr int VK_RETURN = 13, VK_LEFT = 37, VK_RIGHT = 39, VK_DELETE = 46;

} // namespace

// 0x4AABF0
int TrackDataWin::PreferredWidth() const
{
    return owner->gaps[0] + owner->gaps[1] + owner->gaps[2] + 12 * owner->charWidth + 6;
}

// 0x4AAC20
void TrackDataWin::Create(int x, int w)
{
    width = w;
    left = x;
}

// 0x4AACF0
void TrackDataWin::DrawCellText(TrackerDC& dc, int x, int y, const char* lpString, uint8_t a6)
{
    editor::TrackerView& o = *owner;
    const float cw = float(o.charWidth);
    float v6 = 0.0f;
    float v25 = 0.0f;
    const char* v7 = lpString;
    if (!std::strcmp(lpString, kEmptyCell)) {
        v7 = kEmptyCellDots;
        v6 = 0.30000001f;
        v25 = 0.30000001f;
    }
    const float fy = float(y);
    if (o.monoColor) {
        const uint32_t col = LerpColor(o.noteColor, o.bgColor, v6);
        if (o.gaps[0] || o.gaps[1] || o.gaps[2] || a6 != 3) {
            if (a6 & 1)
                dc.TextOut(float(x), fy, v7, 6, col);
            if (a6 & 2) {
                const float v19 = float(x) + o.gaps[0] + 6 * cw;
                if (o.gaps[1]) {
                    dc.TextOut(v19, fy, v7 + 6, 2, col);
                    const float v21 = v19 + o.gaps[1] + 2 * cw;
                    if (o.gaps[2]) {
                        dc.TextOut(v21, fy, v7 + 8, 2, col);
                        dc.TextOut(v21 + o.gaps[2] + 2 * cw, fy, v7 + 10, 2, col);
                    } else {
                        dc.TextOut(v21, fy, v7 + 8, 4, col);
                    }
                } else if (o.gaps[2]) {
                    dc.TextOut(v19, fy, v7 + 6, 4, col);
                    dc.TextOut(v19 + o.gaps[2] + 4 * cw, fy, v7 + 10, 2, col);
                } else {
                    dc.TextOut(v19, fy, v7 + 6, 6, col);
                }
            }
        } else {
            dc.TextOut(float(x), fy, v7, 12, col);
        }
        return;
    }
    if (a6 & 1) {
        dc.TextOut(float(x), fy, v7, 3, LerpColor(o.noteColor, o.bgColor, v6));
        dc.TextOut(cw + float(x) + 2 * cw, fy, v7 + 3, 3, LerpColor(o.instrColor, o.bgColor, v25));
        v6 = v25;
    }
    if (a6 & 2) {
        const float xc = float(x) + o.gaps[0] + 6 * cw;
        dc.TextOut(xc, fy, v7 + 6, 2, LerpColor(o.cmdColor, o.bgColor, v6));
        const float xd = xc + o.gaps[1] + 2 * cw;
        dc.TextOut(xd, fy, v7 + 8, 2, LerpColor(o.level1Color, o.bgColor, v25));
        const float xe = xd + o.gaps[2] + 2 * cw;
        dc.TextOut(xe, fy, v7 + 10, 2, LerpColor(o.level2Color, o.bgColor, v25));
    }
}

// 0x4AB240
void TrackDataWin::DrawLine(TrackerDC& dc, int y, int a5)
{
    editor::TrackerView& o = *owner;
    med::Block* b = o.curBlock;
    if (!b || a5 < 0 || a5 >= b->numLines || track >= b->numTracks)
        return;
    const size_t cell = size_t(a5) * size_t(b->numTracks) + size_t(track);
    const med::NoteCell& n = b->notes[cell];
    const int page = med::app().edit.cmdPage;
    const med::CmdCell c = (page >= 0 && size_t(page) < b->cmdPages.size()) ? b->cmdPages[size_t(page)][cell] : med::CmdCell{};
    const med::EditCursor& e = med::app().edit;
    int v12 = 0;
    if (e.rangeMarked && track >= e.rangeTrack0 && track <= e.rangeTrack1 && a5 >= e.rangeLine0 && a5 <= e.rangeLine1)
        v12 = e.rangeMode;
    std::string v14;
    if (n.note || !n.instr)
        v14 = noteName(n.note);
    else
        v14 = kInstrOnly;
    char String[14];
    std::snprintf(String, sizeof String, "%s %2X%02X%04X", v14.c_str(), unsigned(n.instr), unsigned(c.cmd),
                  unsigned(uint16_t(c.arg2 + (c.arg1 << 8))));
    if (a5 == o.curLine)
        std::memcpy(editLineText, String, sizeof String);
    if (!v12) {
        DrawCellText(dc, 2, y, String, 3);
        return;
    }
    const int v16 = o.charWidth;
    const float top = float(y), h = float(o.lineHeight);
    if (v12 == 1) {
        dc.Fill(1, top, float(6 * v16 + 3 - 1), h, o.selColor);
        DrawCellText(dc, 2, y, String, 1);
        DrawCellText(dc, 2, y, String, 2);
    } else if (v12 == 2) {
        const float l = float(6 * v16 + 3);
        dc.Fill(l, top, float(width - 2) - l, h, o.selColor);
        DrawCellText(dc, 2, y, String, 1);
        DrawCellText(dc, 2, y, String, 2);
    } else if (v12 == 3) {
        dc.Fill(1, top, float(width - 2 - 1), h, o.selColor);
        DrawCellText(dc, 2, y, String, 3);
    }
}

// 0x4AB460
void TrackDataWin::DrawExtra(TrackerDC& dc, int top, int bottom)
{
    const int v5 = owner->cursorY;
    const int v8 = v5 + owner->lineHeight;
    // MED's separator is the button face, made for black on white; on a
    // dark background (the FruityLoops default) the background lifted
    // toward grey, as Vortex Tracker 3's Separators.
    const uint32_t bg = owner->bgColor;
    const int luma = (int((bg >> 16) & 0xFF) * 299 + int((bg >> 8) & 0xFF) * 587 + int(bg & 0xFF) * 114) / 1000;
    const uint32_t face = luma < 128 ? LerpColor(bg, 0xB0B0B0, 0.25f) : GetSysColor(SysColor::BtnFace);
    if (top < v5)
        dc.Fill(float(width - 1), float(top), 1, float(v5 - top), face);
    if (bottom > v8)
        dc.Fill(float(width - 1), float(v8), 1, float(bottom - v8), face);
}

// 0x4AB500
int TrackDataWin::OnSetFocus()
{
    UpdateCaret();
    return 0;
}

// 0x4AB520
int TrackDataWin::OnKillFocus()
{
    caretWidth = 0;
    return 0;
}

// 0x4AB540
bool TrackDataWin::OnKeyDown(int wParam)
{
    if (AltDown() || ControlDown() || ShiftDown()) {
        if (wParam == VK_LEFT && ControlDown() && column && !ShiftDown()) {
            column = 0;
            UpdateCaret();
            return true;
        }
    } else if (wParam == VK_LEFT) {
        if (column) {
            --column;
            UpdateCaret();
            return true;
        }
    } else if (wParam == VK_RIGHT) {
        if (column < 8) {
            ++column;
            UpdateCaret();
            return true;
        }
    }
    return owner->OnKeyDown(wParam);
}

// 0x4AB620
bool TrackDataWin::OnKeyUp()
{
    return owner->MainKeyUp();
}

// 0x4AB650
int TrackDataWin::OnUserMsg(unsigned a2)
{
    if (a2 == 0x500) {
        column = 0;
        owner->FocusTrackWin(track);
        return 0;
    }
    if (a2 == 0x501) {
        column = 8;
        owner->FocusTrackWin(track);
        return 0;
    }
    return 0;
}

// 0x4AB6A0
void TrackDataWin::UpdateCaret()
{
    const int v2 = owner->charWidth * (2 * (column == 0) + 1);
    if (caretWidth != v2)
        caretWidth = v2;
    const int v5 = column;
    int v6 = v5 ? owner->charWidth * (v5 + 3) : 0;
    int v7 = v6 + 2;
    if (v5 >= 3)
        v7 += owner->gaps[0];
    if (v5 >= 5)
        v7 += owner->gaps[1];
    if (v5 >= 7)
        v7 += owner->gaps[2];
    caretX = v7;
    caretY = owner->cursorY;
    owner->Invalidate();
}

// The system caret (CreateCaret with no bitmap inverts the cells under it).
void TrackDataWin::PaintCaret(TrackerDC& dc)
{
    if (caretWidth <= 0)
        return;
    const uint32_t face = GetSysColor(SysColor::BtnFace);
    dc.Fill(float(caretX), float(caretY), float(caretWidth), float(owner->lineHeight), face ^ 0xFFFFFF);
    const int first = column == 0 ? 0 : column + 3;
    const int n = column == 0 ? 3 : 1;
    if (editLineText[0] && first + n <= int(std::strlen(editLineText)))
        dc.TextOut(float(caretX), float(caretY), editLineText + first, n, face);
}

// 0x4AE790
int TrackDataWin::EnterNoteOrDigit(uint8_t a2, int a3, int a4, int a5)
{
    med::AppState& app = med::app();
    med::Song* song = app.curSong.get();
    if (!song || !song->curSubSong)
        return 0;
    med::SubSong& ss = *song->curSubSong;
    int RecursionCount;
    {
        std::lock_guard<std::recursive_mutex> g(ss.position.lock);
        RecursionCount = ss.position.line;
    }
    if (app.player && app.player->playing && ss.followFlag) {
        med::Block* cb = ss.getCurrentBlock();
        if (cb && ++RecursionCount >= cb->numLines)
            --RecursionCount;
    }
    editor::TrackerView& o = *owner;
    const int page = app.edit.cmdPage;
    if (!column) {
        if (a2 || a3 == VK_DELETE || a3 == VK_RETURN) {
            if (!a4) {
                if (a3 == VK_DELETE)
                    a4 = 0;
                else
                    a4 = song->curInstrument + 1;
            }
            int v23 = 2;
            const bool v12 = ShiftDown();
            const bool v26 = ControlDown();
            if (a3 == VK_DELETE) {
                if ((!v26 && !v12) || (med::editor_setCmdAt(0, RecursionCount, track, page), !v26))
                    med::editor_setNoteAt(a2, RecursionCount, track, uint8_t(a4), 127);
            } else if (a3 == VK_RETURN) {
                if (v12)
                    o.SetInstrOnChordTracks(RecursionCount, uint8_t(a4));
                else
                    med::editor_setNoteAt(0, RecursionCount, track, uint8_t(a4), 127);
            } else {
                med::editor_setNoteAt(a2, RecursionCount, track, uint8_t(a4), a5);
            }
            o.InvalidateCells(track, RecursionCount, track, RecursionCount);
            if (o.chordMode) {
                const int cur = app.edit.track;
                if (cur >= 0 && cur < 64)
                    o.chordTracks[size_t(cur)] = 1;
                if (cur + 1 < o.numTrackWins)
                    o.SetCurrentTrack(cur + 1);
                else
                    o.SetCurrentTrack(0);
                o.chordEntered = true;
                return 2;
            }
            if (!app.player || !app.player->playing) {
                if (med::Config::getValue(1707)) {
                    if (app.player)
                        app.player->playBlockLine(song, unsigned(ss.getCurrentBlockIndex()), RecursionCount);
                    v23 = 1;
                }
                o.AdvanceAfterNoteEntry(RecursionCount, track, uint8_t(a4));
            }
            return v23;
        }
        return 0;
    }
    uint8_t v17;
    if (a3 == '0' || a3 == VK_DELETE)
        v17 = 0;
    else if (unsigned(a3 - '1') <= 8)
        v17 = uint8_t(a3 - '0');
    else if (unsigned(a3 - 'A') <= 5)
        v17 = uint8_t(a3 - 55);
    else
        return 0;
    med::editor_setNibbleAt(v17, RecursionCount, track, page, column);
    bool v18 = true;
    bool advance = !med::Config::getValue(1706);
    if (!advance) {
        if (column >= 8) {
            column = 3;
        } else {
            ++column;
            v18 = false;
        }
        UpdateCaret();
        advance = v18;
    }
    if (advance && med::Config::getValue(1705)) {
        const int v20 = editStepLines(RecursionCount);
        if (med::Config::getValue(1709)) {
            // MED wrote past the block's last line here; the port stops there.
            const int lines = o.curBlock ? o.curBlock->numLines : 0;
            for (int v21 = RecursionCount + 1; v21 < RecursionCount + v20 && v21 < lines; ++v21)
                med::editor_setNibbleAt(0, v21, track, page, column);
        }
        med::PlayPosition p(ss.position);
        p.addLines(v20);
        ss.setPosition(p);
    }
    o.InvalidateCells(track, RecursionCount, track, RecursionCount);
    med::host().notify(med::MainMsg::RefreshPosition);
    return 1;
}

// 0x4AD630
int TrackDataWin::OnLButtonDown(int x, int y)
{
    editor::TrackerView& v7 = *owner;
    if (y >= v7.headerHeight) {
        v7.mouseX = int16_t(x);
        v7.mouseY = int16_t(y);
        if (med::app().edit.rangeMarked) {
            v7.ClearSelection();
            return 0;
        }
        int v16 = 0, v15 = 0;
        uint8_t col = 0;
        if (!v7.HitTest(x, y, &v16, &v15, &col)) {
            if (!AltDown())
                med::app().edit.rangeMode = 3;
            else
                med::app().edit.rangeMode = 2 - (col < 6u);
            v7.dragWholeColumn = false;
            v7.SetSelection(v16, v15, v16, v15);
            v7.dragging = true;
        }
    }
    return 0;
}

// 0x4AD720
int TrackDataWin::OnLButtonDblClk(int x, int y)
{
    owner->BeginMouseSelect(x, y, true);
    return 0;
}

// 0x4AD770
int TrackDataWin::OnContextMenu(int x, int y, float wx, float wy)
{
    editor::TrackerView* o = owner;
    if (!o->IsPointInSelection(x, y))
        o->MoveCursorToPoint(x, y);
    ui::PopupMenu(generated::MenuId::TrackerContext, 0, wx, wy, [o](int id) { o->OnCommand(id); });
    return 0;
}

} // namespace tracker
