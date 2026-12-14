#include "tracker/TrackHdrWin.h"

#include "App.h"
#include "LangStrings.h"
#include "editor/TrackerView.h"
#include "ui/PopupMenu.h"
#include "viz/Analyzer.h"
#include "viz/VizSettings.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/MixGroup.h>
#include <med/Player.h>
#include <med/Song.h>

#include <cstdio>

namespace tracker {

namespace {

// GetDialogBaseUnits() of the system font: 8 x 16.
constexpr int kDbuX = 8, kDbuY = 16;
// DEFAULT_GUI_FONT for the buttons and the edit, "bArial" 11 for the number.
constexpr float kGuiEm = 11.0f;

// The header whose name is being edited (one edit at a time).
TrackHdrWin* g_editing = nullptr;

const TrackerUi& Ui() { return (*TheApp().ui)->global<TrackerUi>(); }

void FocusMainWindow()
{
    if (TheApp().ui)
        Ui().set_focus_request(Ui().get_focus_request() + 1);
}

} // namespace

TrackHdrWin::~TrackHdrWin()
{
    if (g_editing == this) {
        g_editing = nullptr;
        if (TheApp().ui)
            Ui().set_name_edit_visible(false);
    }
}

int TrackHdrWin::GetX() const
{
    return left - owner->hScroll;
}

TrackHdrWin::Rc TrackHdrWin::muteRect() const { return {4, 4, 3 * kDbuX, kDbuY + 2}; }
TrackHdrWin::Rc TrackHdrWin::soloRect() const { return {3 * kDbuX + 4 + 2, 4, 3 * kDbuX, kDbuY + 2}; }
TrackHdrWin::Rc TrackHdrWin::groupRect() const { return {groupX, 4, 4 * kDbuX, kDbuY + 2}; }
TrackHdrWin::Rc TrackHdrWin::nameRect() const
{
    const int l = 4, r = width - 4, v15 = 2 * kDbuX;
    return {v15 + l + 2, kDbuY + 4 + 6, r - v15 - l - 2, kDbuY - 2};
}

// 0x4AC9C0
void TrackHdrWin::Create(int x, int w, int h)
{
    left = x;
    width = w;
    height = h;
    const int right = w - 4;
    groupX = right - 4 * kDbuX;
    groupY = kDbuY + 4 + 2;
    hasNameEdit = med::Config::getValue(2200) != 0;
    Update();
}

// 0x4ABA00
void TrackHdrWin::Update()
{
    med::AppState& app = med::app();
    muteChecked = app.player && app.player->trackEnabled[size_t(track)] == 0;
    med::Song* song = app.curSong.get();
    if (song && song->curSubSong) {
        enabled = true;
        if (g_editing != this)
            name = song->curSubSong->trackName[size_t(track)];
        const int v5 = (song->curSubSong->mixGroups ? song->curSubSong->mixGroups->trackGroup[size_t(track)] : 0) + 1;
        char String[8];
        std::snprintf(String, sizeof String, "%s:%02ld", strings::Get(370).c_str(), long(v5));
        groupText = String;
    } else {
        enabled = false;
    }
    owner->Invalidate();
}

// 0x4ABB20
int TrackHdrWin::OnContextMenu(float wx, float wy)
{
    ui::PopupMenu(generated::MenuId::TrackerContext, 0, wx, wy, [o = owner, t = track](int) {
        if (t < int(o->hdrWins.size()) && o->hdrWins[size_t(t)])
            o->hdrWins[size_t(t)]->OnCommand(0, false);
    });
    return 0;
}

// 0x4ABBA0
int TrackHdrWin::OnUserMsg(unsigned a2, const std::string& text)
{
    if (a2 == 0x810A) {
        med::Song* song = med::app().curSong.get();
        if (song && song->curSubSong)
            song->curSubSong->setTrackName(track, text.substr(0, 80));
    } else if (a2 == 0x810B) {
        Update();
    } else {
        return 0;
    }
    FocusMainWindow();
    return 0;
}

// 0x4ABC60
int TrackHdrWin::OnPaint(TrackerDC& dc)
{
    const float w = float(width), h = float(height);
    dc.Fill(0, 0, w, h, GetSysColor(SysColor::BtnFace));
    dc.Fill(w - 1, 0, 1, h, 0x808080);
    dc.Fill(0, h - 1, w, 1, 0x808080);
    dc.Fill(0, 0, 1, h, 0xFFFFFF);
    dc.Fill(0, 0, w, 1, 0xFFFFFF);
    const int l = 4, t = 4, r = width - 4;
    const int v13 = kDbuY;
    dc.Fill(float(l - 1), float(t + v13 + 5), float(r - l + 2), float(v13), 0x808080);
    dc.Fill(float(l + 2 * kDbuX), float(t + v13 + 6), float(r - 2 * kDbuX - l), float(v13 - 2), 0xFFFFFF);
    char String[16];
    std::snprintf(String, sizeof String, "%02d", track + 1);
    // MED drew the number and the name from the top of their boxes (DrawText
    // with GDI's font); with the port's font that sits high, so both are
    // centred in the box (the grey band, the name's field).
    dc.TextOutEm(float(l + 1), float(t + v13 + 5) + (float(v13) - kGuiEm) / 2, String, 0xFFFFFF, kGuiEm);

    // The child controls.
    const uint32_t text = enabled ? GetSysColor(SysColor::BtnText) : 0x808080;
    auto button = [&](const Rc& rc, const std::string& label, bool checked, int id) {
        DrawButton(dc, float(rc.x), float(rc.y), float(rc.w), float(rc.h), checked, pressed_ == id);
        const float cw = kGuiEm * 0.6f;
        const float tx = float(rc.x) + (float(rc.w) - cw * float(label.size())) / 2;
        dc.TextOutEm(tx, float(rc.y) + (float(rc.h) - kGuiEm * 1.125f) / 2, label,
                     checked ? GetSysColor(SysColor::BtnHighlight) : text, kGuiEm);
    };
    button(muteRect(), "M", muteChecked, track);
    button(soloRect(), "S", false, track + 10000);
    button(groupRect(), groupText, groupChecked, track + 64);
    if (hasNameEdit && g_editing != this) {
        const Rc n = nameRect();
        dc.Fill(float(n.x), float(n.y), float(n.w), float(n.h), GetSysColor(SysColor::Window));
        dc.TextOutEm(float(n.x) + 2, float(n.y) + (float(n.h) - kGuiEm) / 2, name, enabled ? GetSysColor(SysColor::WindowText) : 0x808080, kGuiEm);
    }
    if (viz::Current().scopes)
        PaintScope(dc);
    return 0;
}

// Port addition: the track's oscilloscope (the mixer's scope ring for its
// channel), in a box along the bottom of the header, drawn in the
// tracker's colours.
void TrackHdrWin::PaintScope(TrackerDC& dc)
{
    const float x = 4, w = float(width - 8);
    const float h = float(ScopeHeight), y = float(height) - h - 4;
    if (w <= 4)
        return;
    dc.Fill(x - 1, y - 1, w + 2, h + 2, 0x808080);
    dc.Fill(x, y, w, h, owner->bgColor);
    const float mid = y + h / 2;
    dc.Fill(x, mid, w, 1, LerpColor(owner->bgColor, owner->noteColor, 0.18f));
    med::Player* p = med::app().player.get();
    // silent: a flat line (the rings keep what was last played when the
    // mixer stops writing them). Notes played from the keyboard while the
    // song is stopped show too (viz::Sounding).
    if (!p || !viz::Sounding() || track < 0 || track >= 64) {
        dc.Fill(x, mid, w, 1, owner->noteColor);
        return;
    }
    // the latest points, oldest on the left; at most one per pixel
    constexpr int N = med::Mixer::ScopePoints / 2;
    const uint32_t end = p->scopeWrite[size_t(track)].load(std::memory_order_acquire);
    const auto& ring = p->scope[size_t(track)];
    float px = x, py = mid;
    for (int i = 0; i < N; i++) {
        const float v = ring[(end - N + uint32_t(i)) % med::Mixer::ScopePoints].load(std::memory_order_relaxed);
        const float nx = x + w * float(i) / float(N - 1);
        const float ny = mid - v * (h / 2 - 1);
        if (i)
            dc.Line(px, py, nx, ny, owner->noteColor);
        px = nx;
        py = ny;
    }
}

// 0x4AEB90
int TrackHdrWin::OnCommand(int DlgCtrlID, bool fromControl)
{
    med::AppState& app = med::app();
    FocusMainWindow();
    if (DlgCtrlID < 10000) {
        if (DlgCtrlID >= 64) {
            med::Song* song = app.curSong.get();
            if (song && song->curSubSong && song->curSubSong->mixGroups) {
                med::MixGroupList& v16 = *song->curSubSong->mixGroups;
                std::vector<ui::MenuItem> items;
                for (unsigned v17 = 0; v17 < v16.groups.size(); ++v17) {
                    const med::MixGroup* g = v16.group(v17);
                    char NewItem[92];
                    std::snprintf(NewItem, sizeof NewItem, "%02ld: %s", long(v17 + 1), g ? g->name.c_str() : "");
                    ui::MenuItem m;
                    m.id = int(v17 + 1);
                    m.text = NewItem;
                    m.checked = v16.trackGroup[size_t(DlgCtrlID - 64)] == v17;
                    items.push_back(std::move(m));
                }
                const gfx::Rect& a = owner->Area();
                const float wx = a.x + float(owner->lineNumWidth + GetX() + groupX);
                const float wy = a.y + float(groupY);
                const int trackIdx = DlgCtrlID - 64;
                editor::TrackerView* o = owner;
                ui::PopupMenu(items, wx, wy, [o, trackIdx](int v21) {
                    if (trackIdx < int(o->hdrWins.size()) && o->hdrWins[size_t(trackIdx)])
                        o->hdrWins[size_t(trackIdx)]->groupChecked = false;   // BM_SETCHECK 0
                    med::Song* s = med::app().curSong.get();
                    if (v21 && s && s->curSubSong && s->curSubSong->mixGroups)
                        s->curSubSong->mixGroups->setTrackGroup(trackIdx, unsigned(v21 - 1));
                    o->Invalidate();
                });
            }
        } else {
            // BM_GETCHECK of the clicked M box (no control: 0, un-mute).
            const bool checked = fromControl && muteChecked;
            med::host().notify(med::MainMsg::TrackMute, uintptr_t(DlgCtrlID), checked ? 0 : 1);
        }
        return 0;
    }
    med::Player* v6 = app.player.get();
    if (!v6)
        return 0;
    const int v7 = DlgCtrlID - 10000;
    int v8 = 0;
    for (int i = 0; i < 64; ++i)
        if (v6->trackEnabled[size_t(i)])
            ++v8;
    if (v8 == 1 && v6->trackEnabled[size_t(v7)])
        owner->SetAllTracksOn(true);
    else
        owner->SoloTrack(v7);
    return 0;
}

// 0x4AB8A0
void TrackHdrWin::DrawButton(TrackerDC& dc, float x, float y, float w, float h, bool checked, bool pressed)
{
    const uint32_t fill = checked ? GetSysColor(SysColor::BtnShadow) : GetSysColor(SysColor::BtnFace);
    dc.Fill(x + 1, y + 1, w - 2, h - 2, fill);
    // MED framed in the face colour unless pressed; the frame is drawn in
    // the shadow colour so the button shows on the face-coloured header.
    const uint32_t frame = pressed ? 0x000000 : GetSysColor(SysColor::BtnShadow);
    dc.Fill(x, y, w, 1, frame);
    dc.Fill(x, y + h - 1, w, 1, frame);
    dc.Fill(x, y, 1, h, frame);
    dc.Fill(x + w - 1, y, 1, h, frame);
}

// The child controls' mouse handling (BN_CLICKED on release over the
// button; the name edit opens on a click).
bool TrackHdrWin::Mouse(int kind, int button, int x, int y, float wx, float wy)
{
    // kind: 0 down, 1 up; button: 1 left, 2 right
    if (button == 2) {
        if (kind == 1)
            OnContextMenu(wx, wy);
        return true;
    }
    if (button != 1 || !enabled)
        return false;
    auto hit = [&]() -> int {
        if (muteRect().in(x, y)) return track;
        if (soloRect().in(x, y)) return track + 10000;
        if (groupRect().in(x, y)) return track + 64;
        return -1;
    };
    if (kind == 0) {
        pressed_ = hit();
        if (pressed_ < 0 && hasNameEdit && nameRect().in(x, y)) {
            // The edit control takes the focus.
            g_editing = this;
            const Rc n = nameRect();
            const TrackerUi& u = Ui();
            u.set_name_edit_x(float(owner->lineNumWidth + GetX() + n.x));
            u.set_name_edit_y(float(n.y));
            u.set_name_edit_width(float(n.w));
            u.set_name_edit_height(float(n.h + 4));
            u.set_name_edit_text(slint::SharedString(name));
            u.set_name_edit_visible(true);
        }
        owner->Invalidate();
        return true;
    }
    const int id = pressed_;
    pressed_ = -1;
    owner->Invalidate();
    if (id < 0 || id != hit())
        return true;
    // BS_AUTOCHECKBOX toggles itself. (The group button was checked only
    // while its menu was open, which the asynchronous popup cannot tell.)
    if (id == track)
        muteChecked = !muteChecked;
    OnCommand(id);
    return true;
}

// The Slint name edit's end (EditSubclass's 0x810A / 0x810B to the header).
void NameEditDone(bool commit, const std::string& text)
{
    TrackHdrWin* h = g_editing;
    g_editing = nullptr;
    if (TheApp().ui)
        Ui().set_name_edit_visible(false);
    if (h)
        h->OnUserMsg(commit ? 0x810A : 0x810B, text);
}

bool NameEditOpen()
{
    return g_editing != nullptr;
}

} // namespace tracker
