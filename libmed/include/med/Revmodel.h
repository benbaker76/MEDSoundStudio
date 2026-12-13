// Freeverb (Jezar at Dreampoint, public domain) as linked into MED.exe:
// FvComb, FvAllpass and Revmodel, the reverb of a mix group (effect type 3,
// MixGroupFX::reverb at +8). A clean port of the public-domain source with
// MED's tunings and its changes:
//
// * the delay lines are one block inside Revmodel (+616, 25450 floats:
//   102416 bytes in all), in MED's order L/R interleaved per comb;
// * processReplace takes dry and wet as arguments (MixGroupFX::processReverb
//   passes wet = 1 / 2^echoLevel, dry = 1 - wet) instead of the model's own
//   dry / wet1 / wet2 levels;
// * scale constants as compiled: roomsize v * 0.28 + 0.7 (0.69999999f),
//   damp v * 0.4, wet v * 3, fixed gain 0.015, initial wet 1/3
//   (freeverb_initialwet 0xD5B084), initial roomsize 0.84, damp 0.2,
//   width 1, allpass feedback 0.5.
//
// The comb / allpass process() bodies are inlined in processReplace
// (0x4BE010) in MED.exe; they are declared here so the port can keep them as
// functions. Float arithmetic: the x87 code (53-bit precision) keeps every
// intermediate in a register between stores, so process() takes and returns
// double and only the stored state is rounded to float. MED's build has no
// undenormalise() calls; neither has the port.
#pragma once

#include <array>
#include <cstdint>

namespace med {

// Freeverb comb filter, 28 bytes.
class FvComb {
public:
    // 0x404EE0: filterstore = 0, bufidx = 0.
    FvComb();
    // 0x404EF0
    void setBuffer(float* buf, int size);
    // 0x404F10: zero the delay line.
    void mute();
    // 0x404F30: damp1 = v, damp2 = 1 - v.
    void setDamp(float v);
    // 0x404F60
    void setFeedback(float v);
    // Inlined in Revmodel::processReplace (0x4BE010): returns the delayed
    // sample; filterstore = damp1 * filterstore + out * damp2, buffer =
    // filterstore * feedback + input (unrounded filterstore, as the x87 did).
    double process(double input);

    float feedback = 0.0f;      // +0
    float filterstore = 0.0f;   // +4
    float damp1 = 0.0f;         // +8
    float damp2 = 0.0f;         // +12
    float* buffer = nullptr;    // +16 (into Revmodel::buffers)
    int32_t bufsize = 0;        // +20
    int32_t bufidx = 0;         // +24
};

// Freeverb allpass filter, 16 bytes.
class FvAllpass {
public:
    // 0x401000: bufidx = 0.
    FvAllpass();
    // 0x401010
    void setBuffer(float* buf, int size);
    // 0x401030: zero the delay line.
    void mute();
    // 0x401050
    void setFeedback(float v);
    // Inlined in Revmodel::processReplace (0x4BE010): out = buffer - input,
    // buffer = input + bufout * feedback.
    double process(double input);

    float feedback = 0.0f;      // +0
    float* buffer = nullptr;    // +4 (into Revmodel::buffers)
    int32_t bufsize = 0;        // +8
    int32_t bufidx = 0;         // +12
};

// Freeverb's revmodel, 102416 bytes.
class Revmodel {
public:
    static constexpr int NumCombs = 8;
    static constexpr int NumAllpasses = 4;
    static constexpr int StereoSpread = 23;
    // Comb tunings 1116 1188 1277 1356 1422 1491 1557 1617 (R: +23),
    // allpass tunings 556 441 341 225 (R: +23).
    static constexpr int BufferFloats = 25450;

    // 0x4BE570: builds the filters over `buffers` (MED's order: combL[i],
    // combR[i] for i = 0..7, then allpassL[i], allpassR[i]), sets the
    // initial parameters (calling update() after each, as MED) and mute().
    Revmodel();
    // Not copyable: the filters point into this object's buffers.
    Revmodel(const Revmodel&) = delete;
    Revmodel& operator=(const Revmodel&) = delete;

    // 0x4BDFC0: clears all 16 comb and 8 allpass delay lines.
    void mute();
    // 0x4BE010: n frames of stereo in -> out (MED runs it in place: out == in).
    // skip is Freeverb's sample stride; MED's build ignores it (stride 1).
    // outL = inL * dry + (L * wet1 + R * wet2) * wet, outR likewise.
    void processReplace(const float* inL, const float* inR, float* outL, float* outR,
                        long n, int skip, float dry, float wet);
    // 0x4BE410: wet1 = (width + 1) / 2 * wet, wet2 = (1 - width) / 2 * wet,
    // roomsize1 = roomsize, damp1 = damp, gain = 0.015; pushes feedback and
    // damping into the 16 combs.
    void update();
    // 0x4BE4C0: roomsize = v * 0.28 + 0.7; update().
    void setRoomSize(float v);
    // 0x4BE4E0: (roomsize - 0.7) * 3.5714285, the unrounded x87 value
    // (MixGroupFX::processReverb compares it unrounded).
    double getRoomSize() const;
    // 0x4BE4F0: damp = v * 0.4; update().
    void setDamp(float v);
    // 0x4BE520: wet = v * 3; update().
    void setWet(float v);
    // 0x4BE550: width = v; update().
    void setWidth(float v);

    float gain = 0.0f;          // +0  (0.015 after update)
    float roomsize = 0.0f;      // +4
    float roomsize1 = 0.0f;     // +8
    float damp = 0.0f;          // +12
    float damp1 = 0.0f;         // +16
    float wet = 0.0f;           // +20
    float wet1 = 0.0f;          // +24
    float wet2 = 0.0f;          // +28
    float width = 0.0f;         // +32
    float unk36 = 0.0f;         // +36 never written by MED (Freeverb's dry / mode slot)
    std::array<FvComb, NumCombs> combL;          // +40  (28-byte stride)
    std::array<FvComb, NumCombs> combR;          // +264
    std::array<FvAllpass, NumAllpasses> allpassL;  // +488 (16-byte stride)
    std::array<FvAllpass, NumAllpasses> allpassR;  // +552
    std::array<float, BufferFloats> buffers{};   // +616 all delay lines
};

} // namespace med
