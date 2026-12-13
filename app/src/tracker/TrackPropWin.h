// TrackPropWin (vftable 0xB60B1C, 'OctaTrackPropWClass'): one track's row
// of the Track Properties window: its number, volume and pan with their
// values and scroll bars. 64 bytes each, an array at TrackPropsWin+24.
// The row is a TrackPropRow of TrackPropsUi's model
// (app/ui/panels/track-properties.slint); this keeps what MED's row did.
#pragma once

#include <string>

namespace tracker {

class TrackPropWin {
public:
    // 0x4AF0A0
    TrackPropWin() = default;
    // 0x4AF0D0 (scalar deleting dtor 0x4AFB00): its child windows went with it.
    ~TrackPropWin() = default;

    // 0x4AF120: the row of `track`: "%02lu" of track + 1, the labels
    // (strings 372 / 373), the two bars.
    void Create(int track);
    // 0x4AF470: SubSong+114[track] (0..64) into the bar and "%02lu".
    void UpdateVolume();
    // 0x4AF520: SubSong+178[track] (-16..16) into the bar and "%02ld".
    void UpdatePan();
    // 0x4AF5D0: a bar moved (SB_ code, thumb position): the new volume /
    // pan through SubSong::setTrackVolume / setTrackPan, clamped.
    int OnHScroll(bool panBar, unsigned code, int pos);
    // 0x4AF780: the bars take the row's width (the Slint layout does).
    int OnSize() { return 0; }
    // 0x4AF7D0: the row's top and bottom lines (drawn by the .slint).
    int OnPaint() { return 0; }

    int track = 0;   // +24
    // What the row's controls show.
    std::string number;
    int vol = 0;
    int pan = 0;
    std::string volText;
    std::string panText;
    bool enabled = false;
};

} // namespace tracker
