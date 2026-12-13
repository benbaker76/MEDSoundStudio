#include "tracker/TrackPropsWin.h"

#include "App.h"
#include "Commands.h"
#include "LangStrings.h"
#include "panels/Panels.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Song.h>

#include <cstdio>

namespace tracker {

namespace {

constexpr int kDbuY = 16;   // HIWORD(GetDialogBaseUnits())

const TrackPropsUi& Ui() { return (*TheApp().ui)->global<TrackPropsUi>(); }

std::shared_ptr<slint::VectorModel<TrackPropRow>> g_model;

TrackPropRow Row(const TrackPropWin& w)
{
    TrackPropRow r;
    r.number = slint::SharedString(w.number);
    r.vol = w.vol;
    r.pan = w.pan;
    r.vol_text = slint::SharedString(w.volText);
    r.pan_text = slint::SharedString(w.panText);
    r.enabled = w.enabled;
    return r;
}

} // namespace

// 0x4489B0
TrackPropsWin::TrackPropsWin() = default;

// 0x448A20
TrackPropsWin::~TrackPropsWin() = default;

TrackPropsWin& TrackPropsWin::Instance()
{
    static TrackPropsWin w;
    return w;
}

// 0x4AFC90
void TrackPropsWin::Create()
{
    created = true;
    panels::Show(panels::Id::TrackProperties, true);
    pageHeight = int(Ui().get_page_height());
    totalHeight = 0;
    scrollPos = 0;
    for (int v1 = 0; v1 < 64; ++v1) {
        rows[size_t(v1)].Create(v1);
        const int v4 = 6 * kDbuY / 2;   // the row's height
        totalHeight += v4;
        rowHeight = v4;
    }
    ScrollTo(0);
    for (TrackPropWin& r : rows) {
        r.UpdateVolume();
        r.UpdatePan();
    }
    UpdateTitle();
    Publish();
}

// 0x4AEDE0
void TrackPropsWin::UpdateTitle()
{
    long v3 = 0;
    med::Song* song = med::app().curSong.get();
    if (song && song->curSubSong) {
        const med::SubSong& ss = *song->curSubSong;
        for (int i = 0; i < 64; ++i)
            v3 += ss.trackVolume[size_t(i)] * int(ss.trackPan[size_t(i)]) / 64;
    }
    char String[52];
    std::snprintf(String, sizeof String, strings::Get(371).c_str(), v3);
    if (TheApp().ui)
        Ui().set_title(slint::SharedString(String));
}

// 0x4AEEE0
void TrackPropsWin::ScrollTo(int a2)
{
    const int v3 = totalHeight - pageHeight;
    scrollPos = a2;
    if (a2 > v3)
        scrollPos = v3;
    if (scrollPos < 0)
        scrollPos = 0;
    if (TheApp().ui)
        Ui().set_scroll_y(float(-scrollPos));
}

// 0x4AEFB0
int TrackPropsWin::OnVScroll(unsigned a2, int pos)
{
    int v3;
    switch (int16_t(a2)) {
    case 0: v3 = -rowHeight; break;
    case 1: v3 = rowHeight; break;
    case 2: v3 = -pageHeight; break;
    case 3: v3 = pageHeight; break;
    case 4:
    case 5: v3 = pos - scrollPos; break;
    default: return 0;
    }
    if (v3)
        ScrollTo(v3 + scrollPos);
    return 0;
}

// 0x4AF020
bool TrackPropsWin::OnKeyDown(int a2)
{
    scrollPos = int(-Ui().get_scroll_y());   // the ScrollView may have moved
    pageHeight = int(Ui().get_page_height());
    switch (a2) {
    case '!': ScrollTo(scrollPos - pageHeight); return true;
    case '"': ScrollTo(pageHeight + scrollPos); return true;
    case '#': ScrollTo(totalHeight); return true;
    case '$': ScrollTo(0); return true;
    default: return false;   // MWindow::defOnKeyDown
    }
}

// 0x4AFA30
void TrackPropsWin::UpdateTrack(int a2)
{
    if (a2 < 0 || a2 >= 64)
        return;
    TrackPropWin& v3 = rows[size_t(a2)];
    v3.UpdateVolume();
    v3.UpdatePan();
    UpdateTitle();
    Publish(a2);
}

// 0x4AFA60
void TrackPropsWin::UpdateAll()
{
    for (TrackPropWin& r : rows) {
        r.UpdateVolume();
        r.UpdatePan();
    }
    UpdateTitle();
    Publish();
}

// 0x4AFA90
int TrackPropsWin::OnSize(int height)
{
    pageHeight = height;
    ScrollTo(scrollPos);
    return 0;
}

void TrackPropsWin::Publish(int track)
{
    if (!TheApp().ui)
        return;
    if (!g_model) {
        g_model = std::make_shared<slint::VectorModel<TrackPropRow>>();
        for (const TrackPropWin& r : rows)
            g_model->push_back(Row(r));
        Ui().set_rows(g_model);
        return;
    }
    if (track >= 0) {
        g_model->set_row_data(size_t(track), Row(rows[size_t(track)]));
        return;
    }
    for (size_t i = 0; i < rows.size(); i++)
        g_model->set_row_data(i, Row(rows[i]));
}

// cmd_trackProperties (0x449C20, command 40112): new TrackPropsWin, create.
static void cmd_trackProperties()
{
    TrackPropsWin::Instance().Create();
}

MED_UI_STARTUP(60)
{
    const TrackPropsUi& u = Ui();
    u.set_vol_label(slint::SharedString(strings::Get(372)));
    u.set_pan_label(slint::SharedString(strings::Get(373)));
    u.on_volume_scrolled([](int track, int v) {
        if (track >= 0 && track < 64)
            TrackPropsWin::Instance().rows[size_t(track)].OnHScroll(false, 5, v);
    });
    u.on_pan_scrolled([](int track, int v) {
        if (track >= 0 && track < 64)
            TrackPropsWin::Instance().rows[size_t(track)].OnHScroll(true, 5, v);
    });
    u.on_key([](int vk) { return TrackPropsWin::Instance().OnKeyDown(vk); });
    commands::Register(40112, {cmd_trackProperties, nullptr,
                               [] { return panels::Shown(panels::Id::TrackProperties); }});
    // 0x810E (OctaMEDWin::onUserMessage: the window with id 1, updateTrack).
    ui::OnMainMsg(med::MainMsg::TrackProps, [](uintptr_t, intptr_t lParam) {
        if (panels::Shown(panels::Id::TrackProperties))
            TrackPropsWin::Instance().UpdateTrack(int(lParam));
    });
    // A new song or sub-song: the rows read it again.
    ui::OnMainMsg(med::MainMsg::SongChanged, [](uintptr_t, intptr_t) {
        if (panels::Shown(panels::Id::TrackProperties))
            TrackPropsWin::Instance().UpdateAll();
    });
    panels::OnShown(panels::Id::TrackProperties, [](bool shown) {
        if (shown && !TrackPropsWin::Instance().created)
            TrackPropsWin::Instance().Create();
        else if (shown)
            TrackPropsWin::Instance().UpdateAll();
    });
}

} // namespace tracker
