// The audio device: an SDL3 audio stream that asks for samples as it needs
// them. libvt renders them; this only moves them to the hardware.
//
// On the web SDL's Web Audio is used, and the Render callback runs on the
// main thread. (Vortex Tracker 3's AudioWorklet output, AudioWeb.h, is not
// carried over: MED_AUDIO_WORKLET is never defined.)
#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#ifdef MED_AUDIO_WORKLET
#include "audio/AudioWeb.h"
#endif

namespace audio {

class AudioDevice {
public:
    // Fills `frames` frames of interleaved samples in the format opened
    // (bits: 8 unsigned, 16 or 32 signed, -32 float). Called on SDL's audio thread.
    using Render = std::function<void(uint8_t* samples, int frames)>;

    ~AudioDevice() { Close(); }

    // The playback devices SDL knows, by name; an empty name is the default.
    static std::vector<std::string> DeviceNames();

    bool Open(const std::string& deviceName, int sampleRate, int channels, int bits, Render render);
    void Close();
    bool IsOpen() const;
    void Pause(bool paused);

    int SampleRate() const { return sampleRate_; }
    int Channels() const { return channels_; }
    // Frames handed to SDL since Open, and an estimate of how many of them
    // have been heard: what the editor follows during playback.
    uint64_t FramesRendered() const;
    uint64_t FramesPlayed() const;
    // Bytes handed to SDL that it has not played yet.
    uint64_t QueuedBytes() const;
    // How long until what is rendered now is heard: the device's buffer
    // and what SDL still holds (ms).
    unsigned LatencyMs() const;

private:
    static void SDLCALL callback(void* user, SDL_AudioStream* stream, int additional, int total);
    SDL_AudioStream* stream_ = nullptr;
    Render render_;
    int sampleRate_ = 44100;
    int channels_ = 2;
    int bytesPerSample_ = 2;
    std::vector<uint8_t> scratch_;
    std::atomic<uint64_t> framesRendered_{0};
#ifdef MED_AUDIO_WORKLET
    AudioWeb web_;  // used while web_.IsOpen()
#endif
};

} // namespace audio
