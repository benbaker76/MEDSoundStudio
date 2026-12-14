// The visualizations' levels (a port addition, as Vortex Tracker 3's
// pattern bars): a spectrum of what is heard, from the output the audio
// callback renders, and each track's VU level, from the mixer's
// channelPeak (libmed Mixer, measured as each channel plays).
//
// Feed() runs on the audio thread; Update() and the getters on the UI
// thread, once a frame. Levels fall by VT3's decay per frame.
#pragma once

#include <array>
#include <cstdint>

namespace viz {

constexpr int SpecBands = 42;   // VT3's SoundChip::SpecBands

// Audio thread: the samples just rendered (interleaved float stereo).
void Feed(const float* stereo, int frames, int sampleRate);
// UI thread: the spectrum and the VU levels for this frame. `playing`
// false lets everything fall to zero.
void Update(bool playing);
const std::array<float, SpecBands>& Spectrum();
// 0..1 for each of the mixer's channels (= MED's tracks).
const std::array<float, 64>& Vu();
// Something is still visible (bars falling): the frame must be drawn again.
bool Moving();
// The song plays, or a channel sounded in the last few frames (notes played
// from the keyboard while stopped): the tracks' oscilloscopes are live.
bool Sounding();

} // namespace viz
