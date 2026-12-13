// Small helpers of the song dialogs' ports: MED's locked reads of the
// sub-song's position (EnterCriticalSection(SubSong+5464) ... Leave) and
// Player::syncPlayPosition after a position change.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

#include <med/AppState.h>
#include <med/Player.h>

#include <mutex>

namespace song {

// One field of the current sub-song's position, read under its lock; 0
// without a song.
inline int PosField(int med::PlayPosition::*field)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return 0;
    std::lock_guard<std::recursive_mutex> g(ss->position.lock);
    return ss->position.*field;
}

// 0x488500 Player::syncPlayPosition (g_app+1600).
inline void SyncPlayer()
{
    if (med::app().player)
        med::app().player->syncPlayPosition();
}

} // namespace song

#include "dialogs/Dialog.h"

namespace song {

// RangeOpArea / FireRangeOpArea (ui-framework's controls): 0x502 reads the
// scope (low byte 0 song .. 3 track, bit 31 current instrument only) into
// *lParam (0x444560); 0x501 sets it (0x444540).
inline int32_t RangeOpScope(const ui::Dialog& dlg, int id)
{
    int32_t v = 0;
    if (ui::CustomControl* c = dlg.CustomAt(id))
        c->Message(0x502, 0, reinterpret_cast<intptr_t>(&v));
    return v;
}
inline void SetRangeOpScope(const ui::Dialog& dlg, int id, int32_t v)
{
    if (ui::CustomControl* c = dlg.CustomAt(id))
        c->Message(0x501, 0, v);
}

} // namespace song
