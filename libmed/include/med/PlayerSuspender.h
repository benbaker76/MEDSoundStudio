// RAII guard that suspends audio output around structural edits (adding /
// removing mix groups, changing tracks, ...): MED's PlayerSuspender
// (0x4885A0 / 0x489A00). The outermost guard shuts the mixer down (and
// releases the mix groups' buffers) if the player is active; its
// destructor re-initialises the mixer with the current sub-song's
// settings (mix rate cfg 1504, buffer cfg 1501, tracks, stereo, master
// volume, tempo) or stops the player if there is no song any more.
// Nested guards only count (Player::suspendNesting).
//
// MED reached the player through g_app+1600; here through
// med::app().player (med/AppState.h).
#pragma once

namespace med {

class PlayerSuspender {
public:
    PlayerSuspender();    // 0x4885A0
    ~PlayerSuspender();   // 0x489A00

    PlayerSuspender(const PlayerSuspender&) = delete;
    PlayerSuspender& operator=(const PlayerSuspender&) = delete;

private:
    bool suspended_ = false;   // +0 this guard shut the mixer down (re-init in the dtor)
};

} // namespace med
