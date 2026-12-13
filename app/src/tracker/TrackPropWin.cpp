#include "tracker/TrackPropWin.h"

#include <med/AppState.h>
#include <med/Song.h>

#include <cstdio>

namespace tracker {

namespace {
med::SubSong* CurSubSong()
{
    med::Song* s = med::app().curSong.get();
    return s ? s->curSubSong : nullptr;
}
} // namespace

// 0x4AF120
void TrackPropWin::Create(int a4)
{
    track = a4;
    char String[16];   // MED's [4] (_snprintf: three characters)
    std::snprintf(String, sizeof String, "%02lu", static_cast<unsigned long>(a4 + 1));
    number = std::string(String).substr(0, 3);
}

// 0x4AF470
void TrackPropWin::UpdateVolume()
{
    med::SubSong* ss = CurSubSong();
    const int v2 = ss ? ss->trackVolume[size_t(track)] : 0;
    vol = v2;
    enabled = ss != nullptr;
    char String[16];   // MED's [4] (_snprintf: three characters)
    std::snprintf(String, sizeof String, "%02lu", static_cast<unsigned long>(v2));
    volText = std::string(String).substr(0, 3);
}

// 0x4AF520
void TrackPropWin::UpdatePan()
{
    med::SubSong* ss = CurSubSong();
    const int v2 = ss ? ss->trackPan[size_t(track)] : 0;
    pan = v2;
    enabled = ss != nullptr;
    char String[16];   // MED's [4] (_snprintf: three characters)
    std::snprintf(String, sizeof String, "%02ld", long(v2));
    panText = std::string(String).substr(0, 3);
}

// 0x4AF5D0
int TrackPropWin::OnHScroll(bool panBar, unsigned a2, int pos)
{
    med::SubSong* v4 = CurSubSong();
    if (!v4)
        return 0;
    const int v5 = track;
    if (panBar) {
        int v10 = v4->trackPan[size_t(v5)];
        switch (int16_t(a2)) {
        case 0:
            if (--v10 > -16)
                break;
            v4->setTrackPan(v5, -16);
            return 0;
        case 1:
            if (++v10 > 16) {
                v4->setTrackPan(v5, 16);
                return 0;
            }
            break;
        case 2:
            v10 -= 4;
            if (v10 > -16)
                break;
            v4->setTrackPan(v5, -16);
            return 0;
        case 3:
            v10 += 4;
            if (v10 <= 16)
                break;
            v4->setTrackPan(v5, 16);
            return 0;
        case 4:
        case 5:
            v10 = pos;
            break;
        default:
            break;
        }
        v4->setTrackPan(v5, int8_t(v10));
        return 0;
    }
    int v6 = v4->trackVolume[size_t(v5)];
    switch (int16_t(a2)) {
    case 0:
        v4->setTrackVolume(v5, uint8_t(v6 - 1 <= 0 ? 0 : v6 - 1));
        return 0;
    case 1:
        if (++v6 <= 64)
            break;
        v4->setTrackVolume(v5, 64);
        return 0;
    case 2:
        v4->setTrackVolume(v5, uint8_t(v6 - 4 <= 0 ? 0 : v6 - 4));
        return 0;
    case 3:
        v6 += 4;
        if (v6 <= 64)
            break;
        v4->setTrackVolume(v5, 64);
        return 0;
    case 4:
    case 5:
        v6 = pos;
        break;
    default:
        break;
    }
    v4->setTrackVolume(v5, uint8_t(v6));
    return 0;
}

} // namespace tracker
