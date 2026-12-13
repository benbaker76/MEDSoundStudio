// What the ports of ui.instr share: the current song and instrument (MED's
// g_app+1572 and its +10364), the "song modified" notification, sprintf.
#pragma once

#include <med/Song.h>

#include <string>

namespace instr {

// g_app+1572: the song, nullptr when there is none.
med::Song* CurSong();
// 160 * Song+10364 + Song+24: the current instrument, nullptr without a song.
med::Instrument* CurInstrument();
// As app_notifySongModified (0x434E40, app): unless already done, marks the
// song modified and sends MainMsg::SongChanged with lParam 1.
void NotifySongModified();
// MED's sprintf (sub_4DEB80) into a std::string.
std::string Format(const char* fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;

} // namespace instr
