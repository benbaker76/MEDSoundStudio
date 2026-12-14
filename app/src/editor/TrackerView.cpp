#include "editor/TrackerView.h"

#include "App.h"
#include "Commands.h"
#include "tracker/NoteEntry.h"
#include "ui/HostEvents.h"

#include <med/AppState.h>
#include <med/BlockEdit.h>
#include <med/Config.h>
#include <med/EditOps.h>
#include <med/Host.h>
#include <med/Player.h>

#include "viz/Analyzer.h"
#include "viz/VizSettings.h"
#include <med/Song.h>

#include <algorithm>
#include <cmath>

namespace editor {

using tracker::TrackerDC;

namespace {

constexpr int SM_CYEDGE = 2;
constexpr int kDbuY = 16;   // HIWORD(GetDialogBaseUnits())
constexpr int VK_BACK = 8, VK_TAB = 9, VK_ESCAPE = 0x1B, VK_LEFT = 37, VK_UP = 38, VK_RIGHT = 39, VK_DOWN = 40,
              VK_DELETE = 46, VK_OEM_3 = 0xC0;
// g_selectionListenerIds (0xD59AE4): the RangeOpArea controls of the
// transpose and find & replace dialogs.
constexpr int kSelectionListenerIds[] = {0x537, 0x54F};

med::EditCursor& E() { return med::app().edit; }

med::SubSong* CurSubSong()
{
    med::Song* s = med::app().curSong.get();
    return s ? s->curSubSong : nullptr;
}

// SendMessage(mainWnd, 0x8108): the status bar's track / command page.
void SendStatusRefresh() { med::host().notify(med::MainMsg::StatusRefresh); }

} // namespace

// 0x4ACC50
TrackerView::TrackerView() : lineNumWin(this) {}

// 0x4AC090
TrackerView::~TrackerView()
{
    // The program's Slint is gone when the App is destroyed: leave the timer.
    (void)scrollTimer.release();
}

// SendMessage(mainWnd, 0x8100): MED's handler re-synchronised this window
// before returning (syncToSubSong); the subscribers hear it after.
static void SendRefreshPosition(TrackerView* t)
{
    t->SyncToSubSong(false);
    med::host().notify(med::MainMsg::RefreshPosition);
}

// ---- small accessors ---------------------------------------------------------

// 0x4A9E60
void TrackerView::SetSelectMode(int a2)
{
    E().rangeMode = a2;
}

// 0x4A9E90
const std::string& TrackerView::FontInfo(int* a2, int* a3) const
{
    *a2 = fontLineHeight;
    *a3 = fontHeight;
    return fontFace;
}

// 0x4A9EC0
void TrackerView::SetHScroll(int a2)
{
    int v3 = a2;
    if (a2 > totalWidth - clientWidth)
        v3 = totalWidth - clientWidth;
    if (v3 < 0)
        v3 = 0;
    if (v3 != hScroll)
        hScroll = v3;   // ScrollWindowEx
    Invalidate();       // SetScrollInfo
}

// 0x4A9F90
int TrackerView::OnHScroll(unsigned a2, int pos)
{
    int v3;
    switch (int16_t(a2)) {
    case 0: v3 = -charWidth; break;
    case 1: v3 = charWidth; break;
    case 2: v3 = -clientWidth; break;
    case 3: v3 = clientWidth; break;
    case 4:
    case 5: v3 = pos - hScroll; break;
    default: return 0;
    }
    if (v3)
        SetHScroll(v3 + hScroll);
    return 0;
}

// 0x4AA000
int TrackerView::OnVScroll(unsigned a2, int pos)
{
    int v4;
    switch (int16_t(a2)) {
    case 0: v4 = -1; break;
    case 1: v4 = 1; break;
    case 2: v4 = -visibleLines; break;
    case 3: v4 = visibleLines; break;
    case 4:
    case 5: v4 = pos - curLine; break;
    default: return 0;
    }
    if (!v4)
        return 0;
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return 0;
    med::PlayPosition p(ss->position);
    p.setLine(v4 + curLine);
    ss->setPosition(p);
    SendRefreshPosition(this);
    return 0;
}

// 0x4AA120. yOfs: the DC's origin below the window's top (TrackerWin's
// onPaint moves it under the headers); top / bottom are rcPaint's.
void TrackerView::DrawEditLineBar(TrackerDC& dc, int top, int bottom, int yOfs)
{
    const int v5 = cursorY;
    if (top < v5 + yOfs + lineHeight + 1 && bottom > v5 + yOfs - 1) {
        // MED drew the bar in the system's button colours, made for its black
        // on white. On a dark background (the port's FruityLoops default)
        // the bar is the background darkened, as Vortex Tracker 3's
        // SelLineBackground, with a light top and dark bottom edge.
        const uint32_t bg = bgColor;
        const int luma = (int((bg >> 16) & 0xFF) * 299 + int((bg >> 8) & 0xFF) * 587 + int(bg & 0xFF) * 114) / 1000;
        const bool darkBg = luma < 128;
        const uint32_t face = darkBg ? tracker::LerpColor(bg, 0x000000, 0.21f) : tracker::GetSysColor(tracker::SysColor::BtnFace);
        const uint32_t top3d = darkBg ? tracker::LerpColor(bg, 0xFFFFFF, 0.12f) : tracker::GetSysColor(tracker::SysColor::Light3D);
        const uint32_t bottom3d = darkBg ? tracker::LerpColor(bg, 0x000000, 0.45f) : tracker::GetSysColor(tracker::SysColor::BtnShadow);
        dc.Fill(0, float(cursorY), dc.Width(), float(lineHeight), face);
        dc.Fill(0, float(cursorY - 1), dc.Width(), 1, top3d);
        dc.Fill(0, float(lineHeight + cursorY), dc.Width(), 1, bottom3d);
    }
}

// 0x4AA210
int TrackerView::OnSetFocus()
{
    const int v3 = E().track;
    if (v3 < numTrackWins && v3 >= 0)
        FocusTrackWin(v3);
    return 0;
}

// 0x4AA270
void TrackerView::EnsureTrackVisible(int a2)
{
    if (a2 < 0 || a2 >= numTrackWins)
        return;
    const tracker::TrackDataWin& v3 = *trackWins[size_t(a2)];
    const int v4 = v3.GetX();
    const int v5 = v4 + v3.width;
    if (v4 >= 0) {
        if (v5 > clientWidth)
            SetHScroll(v5 + hScroll - clientWidth);
    } else {
        SetHScroll(v4 + hScroll);
    }
}

// 0x4AA2D0
int TrackerView::FirstVisibleTrack() const
{
    for (int v2 = 0; v2 < numTrackWins; ++v2)
        if (trackWins[size_t(v2)]->GetX() >= 0)
            return v2;
    return 0;
}

// 0x4AA310
int TrackerView::LastVisibleTrack() const
{
    for (int v2 = numTrackWins; v2 > 0; --v2) {
        const tracker::TrackDataWin& w = *trackWins[size_t(v2 - 1)];
        if (w.width + w.GetX() <= clientWidth)
            return v2 - 1;
    }
    return 0;
}

// 0x4AA350
void TrackerView::SetCurrentTrack(int a2)
{
    const int v3 = numTrackWins;
    if (v3) {
        int v4 = v3 - 1;
        if (a2 < v4)
            v4 = a2;
        E().track = v4;
    }
    if (E().track >= 0 && E().track < numTrackWins)
        FocusTrackWin(E().track);
    EnsureTrackVisible(a2);
    SendStatusRefresh();
}

// 0x4AA3B0
int TrackerView::ForwardToCurrentTrack(uint8_t a2, int a3, int a4, int a5)
{
    if (!numTrackWins)
        return 0;
    const int cur = E().track;
    if (cur < 0 || cur >= numTrackWins)
        return 0;
    return trackWins[size_t(cur)]->EnterNoteOrDigit(a2, a3, a4, a5);
}

// 0x4AA3F0
int TrackerView::OnLButtonUp()
{
    dragging = false;
    if (scrollTimer) {
        scrollTimer->stop();
        scrollTimer.reset();
    }
    return 0;
}

// 0x4AA430: the cells' rectangle is drawn again (the whole view is).
void TrackerView::InvalidateCells(int, int, int, int)
{
    Invalidate();
}

// 0x4AA510
med::Block* TrackerView::GetSelection(int* a2, int* a3, int* a4, int* a5)
{
    if (!curBlock)
        return nullptr;
    const med::EditCursor& e = E();
    *a2 = std::min(e.rangeTrack0, curBlock->numTracks - 1);
    *a4 = std::min(e.rangeTrack1, curBlock->numTracks - 1);
    *a3 = std::min(e.rangeLine0, curBlock->numLines - 1);
    *a5 = std::min(e.rangeLine1, curBlock->numLines - 1);
    return curBlock;
}

// 0x4AA5A0. MED sent 0x500 (lParam = has selection) to the RangeOpArea
// controls of the open dialogs; here their ports hear a control refresh
// and read app().edit.rangeMarked.
void TrackerView::NotifySelectionChanged()
{
    for (int id : kSelectionListenerIds)
        ui::dispatch::RefreshControl(id, false);
    med::host().refreshControl(1392);
}

// 0x4AA610
uint8_t TrackerView::HitTest(int a2, int a3, int* a4, int* a5, uint8_t* a6)
{
    int v7 = headerHeight;
    uint8_t v20 = 0;
    if (a3 >= v7) {
        const int v8 = clientHeight;
        if (a3 >= v8) {
            v20 = 2;
            a3 = v8 - 1;
        }
    } else {
        v20 = 1;
        a3 = v7;
    }
    int v9 = a2;
    if (a2 >= 0) {
        if (a2 >= clientWidth) {
            v20 |= 8;
            v9 = clientWidth - 1;
        }
    } else {
        v20 |= 4;
        v9 = 0;
    }
    if (numTrackWins > 0 && v9 >= trackWins[0]->GetX()) {
        int v12 = 0;
        for (; v12 < numTrackWins; ++v12) {
            const int v13 = trackWins[size_t(v12)]->GetX();
            if (v9 >= v13 && v9 < trackWins[size_t(v12)]->width + v13) {
                *a4 = v12;
                const int v16 = (v9 - v13 - 2) / charWidth;
                uint8_t v17 = uint8_t(v16 <= 0 ? 0 : v16);
                *a6 = v17;
                if (v17 > 0xB)
                    *a6 = 11;
                break;
            }
        }
        if (v12 >= numTrackWins) {
            v20 |= 8;
            *a4 = numTrackWins - 1;
            *a6 = 11;
        }
    } else {
        // (MED read the first track window even when there was none.)
        *a4 = 0;
        if (numTrackWins <= 0)
            *a6 = 0;
    }
    const int v14 = headerHeight;
    const int v15 = cursorY;
    if (a3 - v14 < v15)
        *a5 = curLine + (a3 - lineHeight - v15 - v14 + 1) / lineHeight;
    else
        *a5 = curLine + (a3 - v14 - v15) / lineHeight;
    if (*a5 >= 0) {
        const int v19 = curBlock ? curBlock->numLines : 1;
        if (*a5 >= v19)
            *a5 = v19 - 1;
    } else {
        *a5 = 0;
    }
    return v20;
}

// 0x4AB0A0
int TrackerView::OnCommand(int a4)
{
    switch (a4) {
    case 0x9CA0:
    case 0x9CA1:
    case 0x9CA2:
    case 0x9CB0:
        // to OctaMEDWin's onCommand (g_app+616)
        commands::Run(a4);
        return 0;
    case 0x9D46:
        // new InsertCmdDlg(main window)->show(): the dialog's port owns 40262.
        commands::Run(a4);
        return 0;
    default:
        return 0;
    }
}

// 0x4AB810
void TrackerView::BeginChordEntry()
{
    if (!chordMode) {
        chordStartTrack = E().track;
        chordMode = true;
        chordEntered = false;
        chordTracks.fill(0);
    }
}

// 0x4AB850
bool TrackerView::ChordAdvanceTrack(bool a2)
{
    if (!chordMode)
        return false;
    const int cur = E().track;
    if (cur >= 0 && cur < 64)
        chordTracks[size_t(cur)] = 1;
    if (cur + 1 < numTrackWins)
        SetCurrentTrack(cur + 1);
    else
        SetCurrentTrack(0);
    if (a2)
        chordEntered = true;
    return true;
}

// 0x4AC120: the edit line's bar where no track window covers it.
int TrackerView::OnPaint(TrackerDC& dc)
{
    if (curBlock)
        DrawEditLineBar(dc, 0, clientHeight, headerHeight);
    return 0;
}

// 0x4AC1A0
void TrackerView::SetCurrentLine(int a2)
{
    int v4 = 0;
    if (curBlock) {
        const int v5 = curBlock->numLines - 1;
        const int v6 = a2 >= v5 ? v5 : a2;
        if (v6 > 0)
            v4 = a2 >= v5 ? v5 : a2;
    }
    if (v4 != curLine) {
        const int v8 = lineHeight * (curLine - v4);
        curLine = v4;
        lineNumWin.ScrollLines(v8);
        for (int v9 = 0; v9 < numTrackWins; ++v9) {
            const int v11 = trackWins[size_t(v9)]->GetX();
            if (v11 < clientWidth && trackWins[size_t(v9)]->width + v11 > 0)
                trackWins[size_t(v9)]->ScrollLines(v8);
        }
    }
    Invalidate();   // SetScrollInfo(SB_VERT)
}

// 0x4AC2A0
bool TrackerView::OnKeyDown(int wParam)
{
    const bool v4 = tracker::ShiftDown();
    const bool v15 = tracker::ControlDown();
    bool v5;
    if (tracker::AltDown() || v4) {
        v5 = v15;
        if (!v15 || !v4)
            return false;
    } else {
        v5 = v15;
    }
    med::EditCursor& e = E();
    if (wParam == VK_LEFT) {
        const int v11 = numTrackWins;
        if (v11) {
            if (v5 && v4) {
                SetHScroll(hScroll - clientWidth);
                SetCurrentTrack(FirstVisibleTrack());
                return true;
            }
            if (e.track > 0 && e.track <= v11)
                e.track = e.track - 1;
            else
                e.track = v11 - 1;
            trackWins[size_t(e.track)]->OnUserMsg(v5 ? 0x500 : 0x501);
            EnsureTrackVisible(e.track);
            SendStatusRefresh();
        }
        return true;
    }
    if (wParam != VK_RIGHT)
        return false;
    const int v8 = numTrackWins;
    if (v8) {
        if (v5 && v4) {
            SetHScroll(clientWidth + hScroll);
            SetCurrentTrack(LastVisibleTrack());
            return true;
        }
        if (e.track >= v8 - 1 || e.track < 0)
            e.track = 0;
        else
            e.track = e.track + 1;
        trackWins[size_t(e.track)]->OnUserMsg(0x500);
        EnsureTrackVisible(e.track);
        SendStatusRefresh();
    }
    return true;
}

// 0x4AC490
bool TrackerView::IsPointInSelection(int a2, int a3)
{
    if (!E().rangeMarked)
        return false;
    int t = 0, l = 0;
    uint8_t col = 0;
    if (!HitTest(a2, a3, &t, &l, &col) && E().rangeMode == 3) {
        int t0 = 0, l0 = 0, t1 = 0, l1 = 0;
        GetSelection(&t0, &l0, &t1, &l1);
        if (t >= t0 && t <= t1 && l >= l0 && l <= l1)
            return true;
    }
    return false;
}

// 0x4AC520
void TrackerView::SetSelection(int a2, int a3, int a4, int a5)
{
    med::EditCursor& e = E();
    if (e.rangeMarked) {
        InvalidateCells(a2, a3, a4, a5);
        e.rangeLine1 = a5;
        e.rangeTrack1 = a4;
        e.rangeTrack0 = a2;
        e.rangeLine0 = a3;
    } else {
        e.anchorLine = a3;
        e.rangeLine0 = a3;
        e.anchorTrack = a2;
        e.rangeTrack0 = a2;
        e.rangeMarked = true;
        InvalidateCells(a2, a3, a4, a5);
        NotifySelectionChanged();
        e.rangeLine1 = a5;
        e.rangeTrack1 = a4;
    }
}

// 0x4AC670
void TrackerView::ExtendSelection(int a2, int a3)
{
    const med::EditCursor& e = E();
    int v3 = e.anchorLine;
    int v4 = a3;
    if (v3 >= a3)
        v4 = v3;
    int v5 = e.anchorTrack;
    int v6 = a2;
    if (v5 >= a2)
        v6 = v5;
    if (v3 >= a3)
        v3 = a3;
    if (v5 >= a2)
        v5 = a2;
    SetSelection(v5, v3, v6, v4);
}

// 0x4AC6F0
void TrackerView::UpdateDragSelection()
{
    int v10 = 0, v11 = 0;
    uint8_t v9 = 0;
    HitTest(mouseX, mouseY, &v10, &v11, &v9);
    const med::EditCursor& e = E();
    if (dragWholeColumn) {
        int v2 = e.anchorTrack;
        int v3 = v10;
        if (v2 >= v10) {
            v3 = e.anchorTrack;
            v2 = v10;
        }
        SetSelection(v2, e.rangeLine0, v3, e.rangeLine1);
        return;
    }
    int v5 = e.anchorLine;
    int v6 = v11;
    if (v5 >= v11)
        v6 = e.anchorLine;
    int v7 = e.anchorTrack;
    int v8 = v10;
    if (v7 >= v10)
        v8 = e.anchorTrack;
    if (v5 >= v11)
        v5 = v11;
    if (v7 >= v10)
        v7 = v10;
    SetSelection(v7, v5, v8, v6);
}

// 0x4AC7A0
void TrackerView::ClearSelection()
{
    med::EditCursor& e = E();
    if (e.rangeMarked) {
        e.rangeMarked = false;
        InvalidateCells(e.rangeTrack0, e.rangeLine0, e.rangeTrack1, e.rangeLine1);
        NotifySelectionChanged();
    }
}

// 0x4AC810
void TrackerView::SetTrackOn(int a2, bool a3)
{
    med::Player* v4 = med::app().player.get();
    if (!v4 || a2 < 0 || a2 >= 64)
        return;
    v4->trackEnabled[size_t(a2)] = a3;
    if (!a3)
        v4->stopTrack(unsigned(a2));
    if (a2 < numTrackWins) {
        tracker::TrackHdrWin& h = *hdrWins[size_t(a2)];
        h.muteChecked = v4->trackEnabled[size_t(h.track)] == 0;
        Invalidate();
    }
}

// 0x4AC880
void TrackerView::SetAllTracksOn(bool a2)
{
    med::Player* v5 = med::app().player.get();
    if (!v5)
        return;
    for (int i = 0; i < 64; ++i) {
        v5->trackEnabled[size_t(i)] = a2;
        if (!a2)
            v5->stopTrack(unsigned(i));
    }
    for (int v6 = 0; v6 < numTrackWins; ++v6) {
        tracker::TrackHdrWin& h = *hdrWins[size_t(v6)];
        h.muteChecked = v5->trackEnabled[size_t(h.track)] == 0;
    }
    Invalidate();
}

// 0x4AC920
void TrackerView::SoloTrack(int a2)
{
    med::Player* v4 = med::app().player.get();
    if (!v4)
        return;
    for (int i = 0; i < 64; ++i) {
        v4->trackEnabled[size_t(i)] = i == a2;
        if (i != a2)
            v4->stopTrack(unsigned(i));
    }
    for (int v6 = 0; v6 < numTrackWins; ++v6) {
        tracker::TrackHdrWin& h = *hdrWins[size_t(v6)];
        h.muteChecked = v4->trackEnabled[size_t(h.track)] == 0;
    }
    Invalidate();
}

// 0x4ACD70 (the client size: the GL area less the line numbers and the
// scroll bars)
int TrackerView::OnSize(int width, int height)
{
    clientHeight = height;
    clientWidth = width;
    const int v4 = lineHeight > 0 ? lineHeight : 1;
    const int v5 = height - v4 - headerHeight + 1;
    visibleLines = v5 / v4;
    cursorY = v5 / 2;
    lineNumWin.Create(0, headerHeight, lineNumWidth, clientHeight + 2 * SM_CYEDGE - headerHeight);
    SetHScroll(hScroll);
    SetCurrentLine(editLine);
    return 0;
}

// 0x4ACED0
void TrackerView::SetNumTrackWindows(int a3)
{
    if (a3 == numTrackWins)
        return;
    while (a3 > numTrackWins) {
        auto v6 = std::make_unique<tracker::TrackDataWin>(this);
        v6->track = numTrackWins;
        auto v7 = std::make_unique<tracker::TrackHdrWin>(this, numTrackWins);
        int x;
        if (numTrackWins) {
            const tracker::TrackDataWin& prev = *trackWins[size_t(numTrackWins - 1)];
            x = prev.width + prev.GetX();
        } else {
            x = hScroll;
        }
        const int left = x + hScroll;
        v6->Create(left, v6->PreferredWidth());
        v7->Create(left, v6->width, headerHeight);
        totalWidth += v6->width;
        trackWins.push_back(std::move(v6));
        hdrWins.push_back(std::move(v7));
        if (!numTrackWins)
            FocusTrackWin(0);
        ++numTrackWins;
    }
    while (numTrackWins > a3) {
        const int v17 = --numTrackWins;
        hdrWins.pop_back();
        std::unique_ptr<tracker::TrackDataWin> v18 = std::move(trackWins.back());
        trackWins.pop_back();
        if (focusedWin_ == v17)
            focusedWin_ = v17 ? -1 : -1;
        totalWidth -= v18->width;
    }
    if (E().track >= numTrackWins) {
        E().track = numTrackWins <= 0 ? 0 : numTrackWins - 1;
        if (E().track < numTrackWins)
            FocusTrackWin(E().track);
    }
    if (focusedWin_ < 0 && numTrackWins > 0 && E().track < numTrackWins)
        FocusTrackWin(E().track);
}

// 0x4AD190
void TrackerView::BeginMouseSelect(int a2, int a3, bool a4)
{
    if (a3 < headerHeight)
        return;
    mouseX = int16_t(a2);
    mouseY = int16_t(a3);
    if (a4 || !E().rangeMarked) {
        int t = 0, l = 0;
        uint8_t col = 0;
        if (!HitTest(a2, a3, &t, &l, &col)) {
            if (!tracker::AltDown())
                E().rangeMode = 3;
            else
                E().rangeMode = 2 - (col < 6u);
            dragWholeColumn = a4;
            if (a4)
                SetSelection(t, 0, t, (curBlock ? curBlock->numLines : 1) - 1);
            else
                SetSelection(t, l, t, l);
            dragging = true;
        }
    } else {
        ClearSelection();
    }
}

// 0x4AD270
void TrackerView::MoveCursorToPoint(int a2, int a3)
{
    if (a3 < headerHeight)
        return;
    med::EditCursor& e = E();
    mouseX = int16_t(a2);
    mouseY = int16_t(a3);
    if (e.rangeMarked) {
        e.rangeMarked = false;
        InvalidateCells(e.rangeTrack0, e.rangeLine0, e.rangeTrack1, e.rangeLine1);
        NotifySelectionChanged();
    }
    int v15 = 0, l = 0;
    uint8_t col = 0;
    if (!HitTest(a2, a3, &v15, &l, &col)) {
        e.rangeMode = 3;
        SetSelection(v15, l, v15, l);
    }
}

// 0x4AD320
int TrackerView::OnTimer()
{
    if (!dragging)
        return 0;
    med::SubSong* ss = CurSubSong();
    if ((dragEdges & 1) && ss) {
        ss->positionCommand(9);
        SendRefreshPosition(this);
    }
    if ((dragEdges & 2) && ss) {
        ss->positionCommand(8);
        SendRefreshPosition(this);
    }
    const med::EditCursor& e = E();
    if ((dragEdges & 4) && e.rangeTrack0 >= 0 && e.rangeTrack0 < numTrackWins)
        SetHScroll(hScroll - trackWins[size_t(e.rangeTrack0)]->width);
    if ((dragEdges & 8) && e.rangeTrack1 >= 0 && e.rangeTrack1 < numTrackWins)
        SetHScroll(hScroll + trackWins[size_t(e.rangeTrack1)]->width);
    UpdateDragSelection();
    return 0;
}

// 0x4AD400
int TrackerView::OnMouseMove(int x, int y)
{
    if (!dragging)
        return 0;
    mouseX = int16_t(x);
    mouseY = int16_t(y);
    int v11 = 0, v12 = 0;
    uint8_t col = 0;
    const uint8_t v6 = HitTest(x, y, &v11, &v12, &col);
    if (v6) {
        dragEdges = v6;
        if (!scrollTimer) {
            scrollTimer = std::make_unique<slint::Timer>();
            scrollTimer->start(slint::TimerMode::Repeated, std::chrono::milliseconds(100), [this] {
                OnTimer();
                TheApp().dirty = true;
            });
        }
    } else if (scrollTimer) {
        scrollTimer->stop();
        scrollTimer.reset();
    }
    if (!dragWholeColumn) {
        ExtendSelection(v11, v12);
        return 0;
    }
    int v8 = E().anchorTrack;
    int v9 = v11;
    if (v8 >= v11) {
        v9 = E().anchorTrack;
        v8 = v11;
    }
    SetSelection(v8, E().rangeLine0, v9, E().rangeLine1);
    return 0;
}

// 0x4AD560
void TrackerView::ToggleSelectTrack()
{
    med::Block* v1 = curBlock;
    if (!v1)
        return;
    med::EditCursor& e = E();
    const bool v2 = !e.rangeMarked;
    e.rangeMode = 3;
    const int v3 = e.track;
    if (!v2 && e.rangeTrack0 == v3 && e.rangeTrack1 == v3 && !e.rangeLine0 && e.rangeLine1 == v1->numLines - 1)
        ClearSelection();
    else
        SetSelection(v3, 0, v3, v1->numLines - 1);
}

// 0x4AD5D0
void TrackerView::ToggleSelectAll()
{
    med::Block* result = curBlock;
    if (!result)
        return;
    med::EditCursor& e = E();
    const bool v2 = !e.rangeMarked;
    e.rangeMode = 3;
    if (v2 || e.rangeTrack0 || e.rangeTrack1 != result->numTracks - 1 || e.rangeLine0 ||
        e.rangeLine1 != result->numLines - 1)
        SetSelection(0, 0, result->numTracks - 1, result->numLines - 1);
    else
        ClearSelection();
}

// 0x4AD830
void TrackerView::Relayout()
{
    SetNumTrackWindows(curBlock ? curBlock->numTracks : 0);
    lineNumWin.OnRefresh();
    for (int v4 = 0; v4 < numTrackWins; ++v4) {
        trackWins[size_t(v4)]->OnRefresh();
        hdrWins[size_t(v4)]->Update();
    }
    SetHScroll(hScroll);
    SetCurrentLine(editLine);
}

// 0x4AD8C0
void TrackerView::CreateOrApplySettings(bool a3)
{
    // The font (+776): MED.cfg's Tracker Font, or the stock fixed font.
    // MED took the cell from GetTextMetrics; the MSDF face's cell at the
    // font's em gives the same 10 x 18 for Courier/-16.
    if (!fontFace.empty()) {
        if (fontHeight < 0)
            fontEm = float(-fontHeight);
        else if (fontHeight > 0)
            fontEm = float(fontHeight) * 0.885f;
        else
            fontEm = 16.0f;
    } else {
        fontEm = 13.34f;   // SYSTEM_FIXED_FONT: 8 x 15
    }
    float adv = TheApp().text.FaceAdvance();
    if (adv <= 0)
        adv = 0.6f;
    charWidth = std::max(1, int(std::lround(adv * fontEm)));
    lineHeight = std::max(1, int(std::lround(fontEm * 1.125f)));
    gaps[0] = uint8_t(med::Config::getValue(2201));
    gaps[1] = uint8_t(med::Config::getValue(2202));
    gaps[2] = uint8_t(med::Config::getValue(2203));
    const int v10 = 2 * SM_CYEDGE;
    headerHeight = kDbuY + v10 + 2;
    if (med::Config::getValue(2200))
        headerHeight *= 2;
    // port addition: the tracks' oscilloscopes, a row under MED's header
    if (viz::Current().scopes)
        headerHeight += tracker::TrackHdrWin::ScopeHeight + 4;
    lineNumWidth = lineNumWin.PreferredWidth();
    if (a3) {
        // The track windows are made again by Relayout (SetNumTrackWindows)
        // at the new font and gaps: their widths are what totalWidth sums,
        // so it starts from none. (Keeping the old windows left totalWidth
        // at 0 when the track count did not change: no horizontal scrolling.)
        hdrWins.clear();
        trackWins.clear();
        numTrackWins = 0;
        focusedWin_ = -1;
        totalWidth = 0;
    }
    hScroll = 0;
    clientWidth = std::max(0, areaW_ - lineNumWidth - ScrollBarSize);
    clientHeight = std::max(0, areaH_ - ScrollBarSize);
    const int v18 = clientHeight - lineHeight - headerHeight + 1;
    visibleLines = v18 / lineHeight;
    cursorY = v18 / 2;
    curLine = 0;
    bgColor = tracker::FromColorRef(uint32_t(med::Config::getValue(2204)));
    lineNumWin.Create(0, headerHeight, lineNumWidth, clientHeight + 2 * SM_CYEDGE - headerHeight);
    noteColor = tracker::FromColorRef(uint32_t(med::Config::getValue(2205)));
    instrColor = tracker::FromColorRef(uint32_t(med::Config::getValue(2206)));
    cmdColor = tracker::FromColorRef(uint32_t(med::Config::getValue(2207)));
    level1Color = tracker::FromColorRef(uint32_t(med::Config::getValue(2208)));
    level2Color = tracker::FromColorRef(uint32_t(med::Config::getValue(2209)));
    selColor = tracker::FromColorRef(uint32_t(med::Config::getValue(2210)));
    const uint32_t v30 = noteColor;
    monoColor = v30 == instrColor && cmdColor == v30 && level1Color == v30 && level2Color == v30;
    Relayout();
    OnSetFocus();
}

// 0x4ADD40
void TrackerView::Create()
{
    const med::TrackerFont& f = med::trackerFont();
    fontFace = f.face;
    fontLineHeight = f.lineHeight;
    fontHeight = f.fontHeight;
    created_ = true;
    CreateOrApplySettings(true);
    SetNumTrackWindows(0);
}

// 0x4ADD60 (MainMsg::TrackerDisplay, 0x8111)
void TrackerView::ReapplySettings()
{
    CreateOrApplySettings(false);
    SetNumTrackWindows(0);
    Relayout();
}

// 0x4ADDB0
void TrackerView::SetCmdPage(int a2)
{
    if (!curBlock)
        return;
    E().cmdPage = a2 >= curBlock->numCmdPages ? 0 : a2;
    Relayout();
    SendStatusRefresh();
}

// 0x4ADDF0
void TrackerView::SetFont(const std::string& a2, int a3, int a4)
{
    fontFace = a2;
    lineHeight = a3;
    fontLineHeight = a3;
    fontHeight = a4;
    CreateOrApplySettings(false);
    SetNumTrackWindows(0);
    Relayout();
    Relayout();
}

// 0x4ADEA0 (MED passed the sub-song's position lock, taken here)
void TrackerView::SyncToSubSong(bool a3)
{
    med::SubSong* ss = CurSubSong();
    if (!ss) {
        curBlock = nullptr;
        curBlockIndex = -1;
        SetNumTrackWindows(0);
        Invalidate();
        return;
    }
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        const int LockCount = ss->position.block;
        if (LockCount != curBlockIndex) {
            a3 = true;
            if (E().rangeMarked)
                ClearSelection();
        }
        const unsigned v5 = unsigned(ss->position.block);
        curBlockIndex = int(v5);
        curBlock = v5 < ss->blocks.size() ? ss->blocks[v5].get() : nullptr;
        editLine = ss->position.line;
    }
    lastPosBlock_ = curBlockIndex;
    lastPosLine_ = editLine;
    med::Block* v9 = curBlock;
    if (v9 && E().cmdPage >= v9->numCmdPages) {
        E().cmdPage = std::max(0, v9->numCmdPages - 1);
        Relayout();
        SendStatusRefresh();
    }
    if (a3) {
        Relayout();
        if (curBlock)
            commands::RefreshStates();   // OctaMEDApp::updateCmdGroup
    } else {
        SetNumTrackWindows(curBlock ? curBlock->numTracks : 0);
        SetCurrentLine(editLine);
    }
    if (dragging && E().rangeMarked)
        UpdateDragSelection();
}

// 0x4AE3B0
void TrackerView::AdvanceAfterNoteEntry(int a2, int a3, uint8_t a4)
{
    med::SubSong* ss = CurSubSong();
    if (ss && med::Config::getValue(1704)) {
        int v4 = tracker::editStepLines(a2);
        if (med::Config::getValue(1709) && curBlock) {
            for (int v5 = 1; v5 < v4; ++v5) {
                const int v14 = (v5 + a2) % curBlock->numLines;
                med::Block* v8 = ss->getCurrentBlock();
                if (!v8 || a3 >= v8->numTracks || v14 >= v8->numLines)
                    continue;
                med::NoteCell& c = v8->note(v14, a3);
                c.note = 0;
                c.instr = a4;
                med::app().modified = true;
            }
        }
        med::PlayPosition p(ss->position);
        p.addLines(v4);
        ss->setPosition(p);
    }
    SendRefreshPosition(this);
}

// 0x4AE550
void TrackerView::FinishChordEntry()
{
    if (!chordMode)
        return;
    chordMode = false;
    SetCurrentTrack(chordStartTrack);
    if (!chordEntered || !med::Config::getValue(1704))
        return;
    med::SubSong* ss = CurSubSong();
    med::Song* song = med::app().curSong.get();
    if (!ss || !song)
        return;
    int RecursionCount;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        RecursionCount = ss->position.line;
    }
    const int v4 = tracker::editStepLines(RecursionCount);
    if (med::Config::getValue(1709) && curBlock) {
        for (int v5 = 1; v5 < v4; ++v5)
            for (int i = 0; i < 64; ++i)
                if (chordTracks[size_t(i)] && i < curBlock->numTracks)
                    med::editor_setNoteAt(0, (RecursionCount + v5) % curBlock->numLines, i,
                                          uint8_t(song->curInstrument + 1), 127);
    }
    med::PlayPosition p(ss->position);
    p.addLines(v4);
    ss->setPosition(p);
    SendRefreshPosition(this);
}

// 0x4AE6F0
void TrackerView::SetInstrOnChordTracks(int a2, uint8_t a3)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    for (int i = 0; i < 64; ++i) {
        if (!chordTracks[size_t(i)])
            continue;
        med::Block* v7 = ss->getCurrentBlock();
        if (!v7 || i >= v7->numTracks || a2 < 0 || a2 >= v7->numLines)
            continue;
        med::NoteCell& c = v7->note(a2, i);
        c.note = 0;
        c.instr = a3;
        med::app().modified = true;
    }
}

// 0x4B3400
void TrackerView::RefreshTrackHeader(int a2)
{
    if (a2 >= 0 && a2 < int(hdrWins.size()) && hdrWins[size_t(a2)])
        hdrWins[size_t(a2)]->Update();
}

// ---- OctaMEDWin's keyboard, the tracker's part --------------------------------

// 0x471D70: OctaMEDWin's WM_KEYDOWN. First its onKeyDown (0x470C00): of
// that switch (ui-main's) the cases that act on the tracker are here
// (Esc / ` toggle edit mode / chord / spacing, Backspace inserts or
// deletes lines and tracks, Tab the command page, Up / Down step the edit
// line, Del erases the marked range); its Ctrl / Alt shortcuts, Space and
// the function keys are left to the main window (returned unused). Then
// the key as a note.
bool TrackerView::MainKeyDown(const Key& k, int vk)
{
    med::AppState& app = med::app();
    med::Song* song = app.curSong.get();
    const bool shift = tracker::ShiftDown();
    const bool ctrl = tracker::ControlDown();
    const bool alt = tracker::AltDown();
    // ---- 0x470C00 ----
    if (vk == VK_ESCAPE) {
        med::Config::toggle(shift ? 1703 : 1701);
        commands::RefreshStates();
        return true;
    }
    if (vk == VK_OEM_3) {
        med::Config::toggle(1702);
        commands::RefreshStates();
        return true;
    }
    if (song && song->curSubSong) {
        med::SubSong& ss = *song->curSubSong;
        switch (vk) {
        case VK_BACK:   // 0x4712ED
            if (!med::Config::getValue(1701))
                return true;
            if (ctrl)
                med::edit_insertDeleteTrack(false, shift);
            else
                med::edit_insertDeleteLineInTrack(!shift);
            return true;
        case VK_TAB:    // 0x4712CD OctaMEDWin::updateCmdPageDisplay (0x46F380)
            SetCmdPage(E().cmdPage + 1);
            return true;
        case VK_UP:     // 0x470D69
        case VK_DOWN: { // 0x470F0A
            const bool up = vk == VK_UP;
            if (tracker::LeftControlDown()) {
                ss.positionCommand(up ? 2 : 5);
            } else if (shift) {
                ss.positionCommand(up ? 3 : 4);
            } else {
                std::lock_guard<std::recursive_mutex> g(ss.position.lock);
                if (med::Config::getValue(1707) && app.player)
                    app.player->playBlockLine(song, unsigned(ss.getCurrentBlockIndex()), ss.getCurrentLine());
                med::PlayPosition p(ss.position);
                if (up)
                    p.subLines(tracker::editStepLinesBack(ss.getCurrentLine()));
                else
                    p.addLines(tracker::editStepLines(ss.getCurrentLine()));
                ss.setPosition(p);
            }
            if (app.player)
                app.player->syncPlayPosition();
            SendRefreshPosition(this);
            return true;
        }
        case VK_DELETE: // 0x4713B6
            if (E().rangeMarked && app.editOps) {
                app.editOps->rangeOperation();
                return true;
            }
            break;
        default:
            break;
        }
    }
    // The rest of 0x470C00's keys are the main window's.
    if (ctrl || alt || vk == 0x20 || (vk >= 0x70 && vk <= 0x7B))
        return false;

    // ---- the key as a note ----
    const int8_t note = tracker::keyToNote(tracker::ScanCode(k));
    int ret = 2;
    const bool chord = med::Config::getValue(1703) != 0;
    const bool edit = med::Config::getValue(1701) != 0;
    if (chord && note)
        BeginChordEntry();
    if (edit)   // SendMessage(mainWnd, 0x8109, vk, note): OctaMEDWin::setCursorPos (0x4B3500)
        ret = song ? ForwardToCurrentTrack(uint8_t(note), vk, 0, 127) : 0;
    if (note && ret > 1 && song) {
        tracker::previewNote(uint8_t(note), unsigned(song->curInstrument), E().track);
        if (!edit && chord)
            ChordAdvanceTrack(false);
    }
    // ret 0: MWindow::defOnKeyDown. A key that was no note outside edit
    // mode did nothing either: it goes on to the main window.
    return ret != 0 && (note != 0 || edit);
}

// 0x46F870
bool TrackerView::MainKeyUp()
{
    if (!med::Config::getValue(1703))
        return false;
    FinishChordEntry();
    return true;
}

// ---- focus -------------------------------------------------------------------

void TrackerView::FocusTrackWin(int idx)
{
    if (idx == focusedWin_)
        return;
    if (focusedWin_ >= 0 && focusedWin_ < numTrackWins)
        trackWins[size_t(focusedWin_)]->OnKillFocus();
    focusedWin_ = idx;
    if (idx >= 0 && idx < numTrackWins)
        trackWins[size_t(idx)]->OnSetFocus();
    Invalidate();
}

bool TrackerView::TrackWinFocused(const tracker::TrackDataWin* w) const
{
    return HasFocus() && w && w->track == focusedWin_;
}

// ---- the GlWidget ------------------------------------------------------------

void TrackerView::Layout()
{
    OnSize(std::max(0, areaW_ - lineNumWidth - ScrollBarSize), std::max(0, areaH_ - ScrollBarSize));
}

void TrackerView::Resized(float w, float h)
{
    areaW_ = int(w);
    areaH_ = int(h);
    if (created_)
        Layout();
}

void TrackerView::Focus(bool gained)
{
    if (gained) {
        focusedWin_ = -1;
        OnSetFocus();
    } else if (focusedWin_ >= 0 && focusedWin_ < numTrackWins) {
        trackWins[size_t(focusedWin_)]->OnKillFocus();
    }
    Invalidate();
}

void TrackerView::Paint(Canvas& c)
{
    if (!created_ && TheApp().ui) {
        areaW_ = int(c.Width());
        areaH_ = int(c.Height());
        Create();
        Layout();
    }
    if (areaW_ != int(c.Width()) || areaH_ != int(c.Height())) {
        areaW_ = int(c.Width());
        areaH_ = int(c.Height());
        Layout();
    }
    // MED re-synchronised on 0x8100 / 0x8101; the frame checks too, so a
    // song replaced or a position moved without a message still shows.
    if (med::SubSong* ss = CurSubSong()) {
        int b, l;
        {
            std::lock_guard<std::recursive_mutex> g(ss->position.lock);
            b = ss->position.block;
            l = ss->position.line;
        }
        med::Block* blk = (b >= 0 && size_t(b) < ss->blocks.size()) ? ss->blocks[size_t(b)].get() : nullptr;
        if (blk != curBlock || (blk && blk->numTracks != numTrackWins))
            SyncToSubSong(true);
        else if (b != lastPosBlock_ || l != lastPosLine_)
            SyncToSubSong(false);
    } else if (curBlock) {
        SyncToSubSong(true);
    }

    const float W = c.Width(), H = c.Height();
    c.Fill(0, 0, W, H, bgColor);
    c.Fill(0, 0, float(lineNumWidth), float(headerHeight), tracker::GetSysColor(tracker::SysColor::BtnFace));
    const float lh = float(lineHeight), cw = float(charWidth);
    const float dispH = float(clientHeight - headerHeight);
    PaintBeatLines(c, dispH);
    PaintBars(c, dispH);
    if (dispH > 0) {
        TrackerDC dc(c, 0, float(headerHeight), float(lineNumWidth), dispH, cw, lh, fontEm);
        lineNumWin.Paint(dc);
    }
    if (clientWidth > 0 && clientHeight > 0) {
        c.PushClip(float(lineNumWidth), 0, float(clientWidth), float(clientHeight));
        if (dispH > 0) {
            TrackerDC dc(c, float(lineNumWidth), float(headerHeight), float(clientWidth), dispH, cw, lh, fontEm);
            OnPaint(dc);
        }
        for (int i = 0; i < numTrackWins; ++i) {
            tracker::TrackDataWin& w = *trackWins[size_t(i)];
            const int x = w.GetX();
            if (x >= clientWidth || x + w.width <= 0)
                continue;
            if (dispH > 0) {
                TrackerDC dc(c, float(lineNumWidth + x), float(headerHeight), float(w.width), dispH, cw, lh, fontEm);
                w.Paint(dc);
                if (TrackWinFocused(&w))
                    w.PaintCaret(dc);
            }
            TrackerDC hdc(c, float(lineNumWidth + x), 0, float(w.width), float(headerHeight), cw, lh, fontEm);
            hdrWins[size_t(i)]->OnPaint(hdc);
        }
        c.PopClip();
    }
    PaintScrollBars(c);
}

// Port addition: each beat's first line (line % the song's Lines/Beat) on
// the highlight colour, across the line numbers and every track, as Vortex
// Tracker 3 highlights its lines (MED.cfg 2290 on / off, 2291 the colour).
// The text and the edit-line bar are drawn over it.
void TrackerView::PaintBeatLines(Canvas& c, float dispH)
{
    med::SubSong* ss = CurSubSong();
    if (!curBlock || !ss || dispH <= 0 || !med::Config::getValue(2290))
        return;
    const int lpb = ss->getLinesPerBeat();
    if (lpb < 2)
        return;
    const uint32_t hl = tracker::FromColorRef(uint32_t(med::Config::getValue(2291)));
    const int first = curLine - cursorY / std::max(1, lineHeight) - 1;
    const int last = curLine + (int(dispH) - cursorY) / std::max(1, lineHeight) + 1;
    const float w = float(lineNumWidth + std::min(clientWidth, std::max(0, totalWidth - hScroll)));
    for (int line = std::max(0, first); line <= last && line < curBlock->numLines; ++line) {
        if (line % lpb)
            continue;
        const float y = float(headerHeight + cursorY + (line - curLine) * lineHeight);
        if (y + lineHeight <= headerHeight || y >= headerHeight + dispH)
            continue;
        const float top = std::max(y, float(headerHeight));
        c.Fill(0, top, w, y + lineHeight - top, hl);
    }
}

namespace {

// VT3's Hue (HSV, full saturation and value): the spectrum's rainbow.
uint32_t Hue(float deg)
{
    const float h = std::fmod(std::max(0.0f, deg), 360.0f) / 60.0f;
    const int hi = int(h);
    const float f = h - float(hi);
    const uint32_t v = 255, p = 0, q = uint32_t(std::lround(255 * (1 - f))), t = uint32_t(std::lround(255 * f));
    uint32_t r, g, b;
    switch (hi) {
    case 0: r = v, g = t, b = p; break;
    case 1: r = q, g = v, b = p; break;
    case 2: r = p, g = v, b = t; break;
    case 3: r = p, g = q, b = v; break;
    case 4: r = t, g = p, b = v; break;
    default: r = v, g = p, b = q; break;
    }
    return (r << 16) | (g << 8) | b;
}

// VT3's Bar1.png gradient: green at the bottom to red at the top.
uint32_t VuColor(float t)
{
    static const uint32_t stops[] = {0x33D900, 0x7FF300, 0xCCFF00, 0xFEFF00, 0xFECF00, 0xFE8300, 0xF93500, 0xC70000};
    const float x = std::clamp(t, 0.0f, 1.0f) * 7;
    const int i = std::min(6, int(x));
    const float k = x - float(i);
    auto mix = [&](int shift) {
        const float a = float((stops[i] >> shift) & 0xFF), b = float((stops[i + 1] >> shift) & 0xFF);
        return uint32_t(std::lround(a + (b - a) * k)) << shift;
    };
    return mix(16) | mix(8) | mix(0);
}

} // namespace

// Port addition (Settings > Visualizations, as Vortex Tracker 3's pattern
// bars): while anything sounds (the song, notes played from the keyboard),
// the output's spectrum across the tracks and each track's VU meter, rising
// from the cursor line (half way up, as VT3's original, or all the way) and
// falling away after. Under the text, see-through (the opacity setting).
void TrackerView::PaintBars(Canvas& c, float dispH)
{
    const viz::Settings& vs = viz::Current();
    med::Player* p = med::app().player.get();
    if (!curBlock || dispH <= 0 || !p || !viz::Moving() || (!vs.spectrum && !vs.vu))
        return;
    // VT3: both end at the cursor line; the original rises half way to the
    // top (CenterLineIndex / 2 lines), the other all the way.
    const float top = float(headerHeight);
    const float full = float(std::max(0, cursorY - 1));
    const float h = vs.height ? full : full / 2;
    const float spanBottom = top + full;
    const float x0 = float(lineNumWidth);
    const float w = float(std::min(clientWidth, std::max(0, totalWidth - hScroll)));
    if (h <= 0 || w <= 0)
        return;
    const float alpha = float(vs.opacity) / 100.0f;
    if (vs.spectrum) {
        const auto& spec = viz::Spectrum();
        const float bw = w / float(viz::SpecBands);
        for (int i = 0; i < viz::SpecBands; i++) {
            const float level = std::clamp(spec[size_t(i)], 0.0f, 1.0f);
            if (level <= 0)
                continue;
            const uint32_t col = vs.colours ? noteColor : Hue(360.0f * (1.0f - float(i) / float(viz::SpecBands - 1)));
            c.Fill(x0 + float(i) * bw, spanBottom - h * level, std::max(1.0f, bw - 1), h * level, col, alpha);
        }
    }
    if (vs.vu) {
        const auto& vu = viz::Vu();
        const float vuW = 3.0f * float(charWidth);
        for (int i = 0; i < numTrackWins && i < int(vu.size()); i++) {
            const float level = std::clamp(vu[size_t(i)], 0.0f, 1.0f);
            if (level <= 0)
                continue;
            const tracker::TrackDataWin& tw = *trackWins[size_t(i)];
            const float x = x0 + float(tw.GetX()) + float(tw.width) / 2 - vuW / 2;
            if (x + vuW <= x0 || x >= x0 + w)
                continue;
            // one solid bar, green at the bottom to red at the top, in
            // slices of 2 pixels (the colour by height)
            const float barH = h * level;
            for (float y = 0; y < barH; y += 2) {
                const float sh = std::min(2.0f, barH - y);
                c.Fill(x, spanBottom - y - sh, vuW, sh, VuColor((y + sh / 2) / h), alpha);
            }
        }
    }
}

void TrackerView::PaintScrollBars(Canvas& c)
{
    const float sb = float(ScrollBarSize);
    const float vx = float(lineNumWidth + clientWidth), hy = float(clientHeight);
    const uint32_t track = tracker::GetSysColor(tracker::SysColor::Light3D);
    const uint32_t thumb = tracker::GetSysColor(tracker::SysColor::BtnShadow);
    const uint32_t face = tracker::GetSysColor(tracker::SysColor::BtnFace);
    c.Fill(vx, 0, sb, hy, track);
    c.Fill(float(lineNumWidth), hy, float(clientWidth), sb, track);
    c.Fill(0, hy, float(lineNumWidth), sb, face);
    c.Fill(vx, hy, sb, sb, face);
    // SB_VERT: 0 .. visibleLines + numLines - 2, page visibleLines, pos curLine.
    if (curBlock && hy > 0) {
        const float range = float(std::max(1, visibleLines + curBlock->numLines - 1));
        const float len = std::max(8.0f, hy * float(std::max(1, visibleLines)) / range);
        const float span = float(std::max(1, curBlock->numLines - 1));
        const float y = (hy - len) * float(curLine) / span;
        c.Fill(vx + 2, y, sb - 4, len, thumb);
    }
    // SB_HORZ: 0 .. totalWidth - 1, page clientWidth, pos hScroll.
    if (totalWidth > clientWidth && clientWidth > 0) {
        const float len = std::max(8.0f, float(clientWidth) * float(clientWidth) / float(totalWidth));
        const float x = (float(clientWidth) - len) * float(hScroll) / float(totalWidth - clientWidth);
        c.Fill(float(lineNumWidth) + x, hy + 2, len, sb - 4, thumb);
    }
}

bool TrackerView::ScrollBarMouse(const Mouse& m)
{
    const float sb = float(ScrollBarSize);
    const float vx = float(lineNumWidth + clientWidth), hy = float(clientHeight);
    if (m.kind == Mouse::Kind::Up && sbDrag_) {
        sbDrag_ = 0;
        return true;
    }
    if (m.kind == Mouse::Kind::Move && sbDrag_) {
        if (sbDrag_ == 1 && curBlock) {
            const float range = float(std::max(1, visibleLines + curBlock->numLines - 1));
            const float len = std::max(8.0f, hy * float(std::max(1, visibleLines)) / range);
            const float span = float(std::max(1, curBlock->numLines - 1));
            const float t = std::clamp((m.y - sbGrab_) / std::max(1.0f, hy - len), 0.0f, 1.0f);
            OnVScroll(5, int(std::lround(t * span)));
        } else if (sbDrag_ == 2 && totalWidth > clientWidth) {
            const float len = std::max(8.0f, float(clientWidth) * float(clientWidth) / float(totalWidth));
            const float t = std::clamp((m.x - float(lineNumWidth) - sbGrab_) / std::max(1.0f, float(clientWidth) - len), 0.0f, 1.0f);
            OnHScroll(5, int(std::lround(t * float(totalWidth - clientWidth))));
        }
        return true;
    }
    if (m.kind != Mouse::Kind::Down && m.kind != Mouse::Kind::DoubleClick)
        return false;
    if (m.button != Mouse::Button::Left)
        return m.x >= vx || m.y >= hy;
    if (m.x >= vx && m.x < vx + sb && m.y < hy) {
        if (!curBlock)
            return true;
        const float range = float(std::max(1, visibleLines + curBlock->numLines - 1));
        const float len = std::max(8.0f, hy * float(std::max(1, visibleLines)) / range);
        const float span = float(std::max(1, curBlock->numLines - 1));
        const float y = (hy - len) * float(curLine) / span;
        if (m.y < y)
            OnVScroll(2, 0);
        else if (m.y >= y + len)
            OnVScroll(3, 0);
        else {
            sbDrag_ = 1;
            sbGrab_ = m.y - y;
        }
        return true;
    }
    if (m.y >= hy && m.y < hy + sb && m.x >= float(lineNumWidth) && m.x < vx) {
        if (totalWidth <= clientWidth)
            return true;
        const float len = std::max(8.0f, float(clientWidth) * float(clientWidth) / float(totalWidth));
        const float x = float(lineNumWidth) + (float(clientWidth) - len) * float(hScroll) / float(totalWidth - clientWidth);
        if (m.x < x)
            OnHScroll(2, 0);
        else if (m.x >= x + len)
            OnHScroll(3, 0);
        else {
            sbDrag_ = 2;
            sbGrab_ = m.x - x;
        }
        return true;
    }
    return m.x >= vx || m.y >= hy;
}

void TrackerView::MouseEvent(const Mouse& m)
{
    if (!created_)
        return;
    if (tracker::NameEditOpen() && m.kind == Mouse::Kind::Down) {
        const TrackerUi& u = (*TheApp().ui)->global<TrackerUi>();
        const auto t = u.get_name_edit_text();
        tracker::NameEditDone(true, std::string(t.data(), t.size()));
    }
    if (ScrollBarMouse(m))
        return;
    const int tx = int(std::floor(m.x)) - lineNumWidth;
    const int ty = int(std::floor(m.y));
    const float wx = Area().x + m.x, wy = Area().y + m.y;
    if (m.kind == Mouse::Kind::Move) {
        OnMouseMove(tx, ty);
        return;
    }
    if (m.kind == Mouse::Kind::Up && m.button == Mouse::Button::Left && dragging) {
        OnLButtonUp();
        return;
    }
    if (tx < 0)
        return;   // LineNumberWin: no mouse handlers
    // Which child window is under the point.
    int idx = -1;
    for (int i = 0; i < numTrackWins; ++i) {
        const int x = trackWins[size_t(i)]->GetX();
        if (tx >= x && tx < x + trackWins[size_t(i)]->width) {
            idx = i;
            break;
        }
    }
    if (idx < 0)
        return;   // TrackerWin's own area
    if (ty < headerHeight) {
        const int kind = m.kind == Mouse::Kind::Up ? 1 : 0;
        const int button = m.button == Mouse::Button::Left ? 1 : m.button == Mouse::Button::Right ? 2 : 0;
        hdrWins[size_t(idx)]->Mouse(kind, button, tx - hdrWins[size_t(idx)]->GetX(), ty, wx, wy);
        return;
    }
    tracker::TrackDataWin& w = *trackWins[size_t(idx)];
    if (m.button == Mouse::Button::Left) {
        if (m.kind == Mouse::Kind::Down)
            w.OnLButtonDown(tx, ty);
        else if (m.kind == Mouse::Kind::DoubleClick)
            w.OnLButtonDblClk(tx, ty);
    } else if (m.button == Mouse::Button::Right && m.kind == Mouse::Kind::Up) {
        w.OnContextMenu(tx, ty, wx, wy);   // WM_CONTEXTMENU
    }
    Invalidate();
}

bool TrackerView::Wheel(float, float dy, const Mouse&)
{
    // MED's tracker had no wheel handling of its own; the wheel scrolls as
    // its scroll bar's arrows do.
    if (!created_ || dy == 0)
        return false;
    OnVScroll(dy > 0 ? 1 : 0, 0);
    return true;
}

bool TrackerView::KeyDown(const Key& k)
{
    if (!created_ || tracker::NameEditOpen())
        return false;
    const int vk = keys::VirtualKey(k);
    if (!vk)
        return false;
    bool used;
    const int cur = focusedWin_;
    if (cur >= 0 && cur < numTrackWins)
        used = trackWins[size_t(cur)]->OnKeyDown(vk);
    else
        used = OnKeyDown(vk);
    if (!used)
        used = MainKeyDown(k, vk);
    if (used)
        Invalidate();
    return used;
}

bool TrackerView::KeyUp(const Key& k)
{
    (void)k;
    if (!created_)
        return false;
    const int cur = focusedWin_;
    if (cur >= 0 && cur < numTrackWins)
        return trackWins[size_t(cur)]->OnKeyUp();
    return MainKeyUp();
}

} // namespace editor
