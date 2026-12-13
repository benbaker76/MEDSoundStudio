#include "instr/InstrCommon.h"

#include <med/AppState.h>
#include <med/Host.h>

#include <cstdarg>
#include <cstdio>

namespace instr {

med::Song* CurSong()
{
    return med::app().curSong.get();
}

med::Instrument* CurInstrument()
{
    med::Song* s = CurSong();
    return s ? s->instrument(unsigned(s->curInstrument)) : nullptr;
}

void NotifySongModified()
{
    med::AppState& a = med::app();
    if (!a.modified) {
        a.modified = true;
        med::host().notify(med::MainMsg::SongChanged, 0, 1);
    }
}

std::string Format(const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return buf;
}

} // namespace instr
