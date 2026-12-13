// TrackHdrWin (vftable 0xB605DC, 'OctaTrackHdrClass'): the header above
// each track: "M" (mute, a push-like check box, control id = track), "S"
// (solo, id track + 10000), the mix group button "G:nn" (id track + 64,
// a menu of the sub-song's groups), and with Show Track Names (config 2200)
// the track's name in an edit field under them, the track number left of
// it. MED's buttons were Win32 child controls; here they are drawn and
// hit-tested by the header, the name edit is a Slint text box over it
// (TrackerUi in app/ui/panels/tracker.slint).
#pragma once

#include "tracker/TrackerDC.h"

#include <string>

namespace editor {
class TrackerView;
}

namespace tracker {

class TrackHdrWin {
public:
    // The oscilloscope row under MED's header (Settings > Visualizations).
    static constexpr int ScopeHeight = 24;
    TrackHdrWin(editor::TrackerView* owner, int track) : owner(owner), track(track) {}
    // scalar deleting dtor 0x4ABFE0 (destroys the M button and the name edit)
    ~TrackHdrWin();

    // 0x4AC9C0: the header at x (TrackerWin's client, unscrolled) w x h,
    // its buttons and name edit, then update().
    void Create(int x, int w, int h);
    // 0x4ABA00: M from the player's track switch (Player+88148), the name
    // (unless being edited), "G:%02ld" of the track's mix group (SubSong+5804).
    void Update();
    // 0x4ABB20: MENU 181 (its commands come back to onCommand, see there).
    int OnContextMenu(float wx, float wy);
    // 0x4ABBA0: 0x810A the name edit's text to the track name
    // (SubSong::setTrackName), 0x810B update(); then the focus goes back
    // to the main window (the tracker).
    int OnUserMsg(unsigned msg, const std::string& text = {});
    // 0x4ABC60: the frame, the name box and the track number "%02d".
    int OnPaint(TrackerDC& dc);
    void PaintScope(TrackerDC& dc);
    // 0x4AEB90: a button (control id) or, for menu commands (no control:
    // id 0), MED's GetDlgCtrlID(NULL) = 0 path.
    int OnCommand(int ctrlId, bool fromControl = true);
    // 0x4AB8A0 customDrawButton (TrackHdrWin's WM_DRAWITEM): ODT_BUTTON
    // face, COLOR_BTNSHADOW when checked, a black frame when pressed.
    static void DrawButton(TrackerDC& dc, float x, float y, float w, float h, bool checked, bool pressed);

    // Mouse in the header's coordinates; true when used.
    bool Mouse(int kind, int button, int x, int y, float wx, float wy);

    int GetX() const;

    editor::TrackerView* owner;   // +28 of the windows' MWindow base (here the TrackerWin)
    int track;                    // +24
    int left = 0;
    int width = 0;
    int height = 0;
    int groupX = 0;               // +44 the group button's x (its menu's place)
    int groupY = 0;               // +48
    bool hasNameEdit = false;     // +36 created (config 2200)
    // what update() put in the controls
    bool muteChecked = false;     // +28 BM_SETCHECK
    bool groupChecked = false;    // +40 (BS_PUSHLIKE check box)
    bool enabled = false;
    std::string name;
    std::string groupText;

private:
    struct Rc { int x, y, w, h; bool in(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; } };
    Rc muteRect() const;
    Rc soloRect() const;
    Rc groupRect() const;
    Rc nameRect() const;
    int pressed_ = -1;   // control id of the button held down
};

// The name edit closed: commit (Enter, Tab, focus lost: 0x810A) or not
// (Esc: 0x810B), to the header being edited.
void NameEditDone(bool commit, const std::string& text);
bool NameEditOpen();

} // namespace tracker
