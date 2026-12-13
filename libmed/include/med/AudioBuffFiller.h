// AudioBuffFiller (RTTI, vftable 0xB5BF7C, 4 bytes): the interface MED's
// output devices pulled rendered audio through. AudioDevice (DirectSound /
// ASIO, +92), the WinAmp-out play/record loop (RenderDlg::playRecord
// 0x4579F0) and the record-song-to-disk path all called vtable +4 with a
// timestamp, an int32 mix buffer and its size in bytes. Mixer (and through
// it Player) is the only implementation.
//
// In libmed nothing drives it but Mixer's own render entry
// (Mixer::render, med/Mixer.h), called by the app's SDL3 audio callback, and
// the offline renderers (medcli, record song as sample).
#pragma once

#include <cstdint>

namespace med {

class AudioBuffFiller {
public:
    // 0x47F2C0
    AudioBuffFiller() = default;
    // 0x4309D0 (vtable +0; scalar deleting dtor 0x4309E0)
    virtual ~AudioBuffFiller() = default;

    // vtable +4 (pure in MED: _purecall 0x4DAAE1).
    // timeMs: output time of out[0] in the device's clock (ms); the
    // filler stamps scheduled events (positions, MIDI) relative to it.
    // out: int32 samples, interleaved when stereo; bytes: size of out in
    // bytes (4 per sample, 8 per stereo frame).
    virtual void fillBuffer(uint32_t timeMs, int32_t* out, unsigned bytes) = 0;
};

} // namespace med
