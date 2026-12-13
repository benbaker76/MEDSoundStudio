// TrackPropsWin (vftable 0xB5C914, 'OctaTrackPropsWClass', window id 1):
// the Track Properties window (cmd_trackProperties 0x449C20, command
// 40112): 64 TrackPropWin rows in a scrolled window titled with the total
// balance. Here the "track-properties" panel (panels::Id::TrackProperties,
// app/ui/panels/track-properties.slint).
#pragma once

#include "tracker/TrackPropWin.h"

#include <array>

namespace tracker {

class TrackPropsWin {
public:
    // 0x4489B0: the 64 rows (TrackPropWin ctor each).
    TrackPropsWin();
    // 0x448A20 (scalar deleting dtor 0x449C90)
    ~TrackPropsWin();

    // The one window (MWindow::createWindow brought an open one to the
    // front instead of making a second).
    static TrackPropsWin& Instance();

    // 0x4AFC90: the window, its rows (rowHeight / total height), scroll
    // to 0, every row's values, the title.
    void Create();
    // 0x4AEDE0: string 371 with the sum over the 64 tracks of
    // volume * pan / 64 of the current sub-song.
    void UpdateTitle();
    // 0x4AEEE0: the vertical position clamped to 0 .. total - page.
    void ScrollTo(int pos);
    // 0x4AEFB0
    int OnVScroll(unsigned code, int pos);
    // 0x4AF020: PgUp / PgDn by a page, End / Home.
    bool OnKeyDown(int vk);
    // 0x4AFA30: one row's values and the title (MainMsg::TrackProps 0x810E).
    void UpdateTrack(int track);
    // 0x4AFA60
    void UpdateAll();
    // 0x4AFA90: the page height, the rows' width, the position again.
    int OnSize(int height);

    // Pushes the rows to TrackPropsUi.
    void Publish(int track = -1);

    std::array<TrackPropWin, 64> rows;   // +24 (64 bytes each)
    int pageHeight = 0;                  // +4120
    int rowHeight = 0;                   // +4124
    int scrollPos = 0;                   // +4128
    int totalHeight = 0;                 // +4132
    bool created = false;
};

} // namespace tracker
