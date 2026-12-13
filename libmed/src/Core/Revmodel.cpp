// Freeverb (Jezar at Dreampoint, public domain) as compiled into MED.exe:
// the reverb of a mix group (effect type 3). See med/Revmodel.h for MED's
// changes to the original source.
#include "med/Revmodel.h"

#include <cstddef>

namespace med {

namespace {

// The Freeverb tunings at 44.1 kHz, as laid out by MED's constructor.
constexpr int CombTuning[Revmodel::NumCombs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
constexpr int AllpassTuning[Revmodel::NumAllpasses] = {556, 441, 341, 225};

// freeverb_initialwet (0xD5B084): 1/3 as a float.
constexpr float InitialWet = 1.0f / 3.0f;

} // namespace

// ---------------------------------------------------------------------------
// FvComb

// 0x404EE0
FvComb::FvComb() : filterstore(0.0f), bufidx(0) {}

// 0x404EF0
void FvComb::setBuffer(float* buf, int size)
{
    buffer = buf;
    bufsize = size;
}

// 0x404F10
void FvComb::mute()
{
    for (int i = 0; i < bufsize; ++i)
        buffer[i] = 0.0f;
}

// 0x404F30
void FvComb::setDamp(float v)
{
    damp1 = v;
    damp2 = float(1.0 - double(v));
}

// 0x404F60
void FvComb::setFeedback(float v)
{
    feedback = v;
}

// Inlined in 0x4BE010.
double FvComb::process(double input)
{
    double output = buffer[bufidx];
    double store = double(damp1) * double(filterstore) + output * double(damp2);
    filterstore = float(store);
    buffer[bufidx] = float(store * double(feedback) + input);
    if (++bufidx >= bufsize)
        bufidx = 0;
    return output;
}

// ---------------------------------------------------------------------------
// FvAllpass

// 0x401000
FvAllpass::FvAllpass() : bufidx(0) {}

// 0x401010
void FvAllpass::setBuffer(float* buf, int size)
{
    buffer = buf;
    bufsize = size;
}

// 0x401030
void FvAllpass::mute()
{
    for (int i = 0; i < bufsize; ++i)
        buffer[i] = 0.0f;
}

// 0x401050
void FvAllpass::setFeedback(float v)
{
    feedback = v;
}

// Inlined in 0x4BE010.
double FvAllpass::process(double input)
{
    double bufout = buffer[bufidx];
    double output = bufout - input;
    buffer[bufidx] = float(input + bufout * double(feedback));
    if (++bufidx >= bufsize)
        bufidx = 0;
    return output;
}

// ---------------------------------------------------------------------------
// Revmodel

// 0x4BE570
Revmodel::Revmodel()
{
    wet = 0.0f;
    width = 0.0f;
    // MED's order inside the one buffer block: combL[i], combR[i] for each
    // i, then allpassL[i], allpassR[i].
    float* p = buffers.data();
    for (int i = 0; i < NumCombs; ++i) {
        combL[std::size_t(i)].setBuffer(p, CombTuning[i]);
        p += CombTuning[i];
        combR[std::size_t(i)].setBuffer(p, CombTuning[i] + StereoSpread);
        p += CombTuning[i] + StereoSpread;
    }
    for (int i = 0; i < NumAllpasses; ++i) {
        allpassL[std::size_t(i)].setBuffer(p, AllpassTuning[i]);
        p += AllpassTuning[i];
        allpassR[std::size_t(i)].setBuffer(p, AllpassTuning[i] + StereoSpread);
        p += AllpassTuning[i] + StereoSpread;
    }
    for (int i = 0; i < NumAllpasses; ++i) {
        allpassL[std::size_t(i)].setFeedback(0.5f);
        allpassR[std::size_t(i)].setFeedback(0.5f);
    }
    // Freeverb's setters, inlined: damp (initialdamp 0.5 * scaledamp 0.4)
    // is stored directly, then wet, room size and width, each followed by
    // update() as in MED.
    damp = 0.2f;
    update();
    wet = float(double(InitialWet) * 3.0);
    update();
    roomsize = 0.84f;
    update();
    width = 1.0f;
    update();
    mute();
}

// 0x4BDFC0
void Revmodel::mute()
{
    for (int i = 0; i < NumCombs; ++i) {
        combL[std::size_t(i)].mute();
        combR[std::size_t(i)].mute();
    }
    for (int i = 0; i < NumAllpasses; ++i) {
        allpassL[std::size_t(i)].mute();
        allpassR[std::size_t(i)].mute();
    }
}

// 0x4BE010
void Revmodel::processReplace(const float* inL, const float* inR, float* outL, float* outR,
                              long n, int /*skip*/, float dry, float wet_)
{
    for (long k = 0; k < n; ++k) {
        double input = (double(inL[k]) + double(inR[k])) * double(gain);

        // The compiled loop runs the combs in pairs and keeps two partial
        // sums per channel (even / odd combs), added at the end.
        double lEven = 0.0, lOdd = 0.0, rEven = 0.0, rOdd = 0.0;
        for (int i = 0; i < NumCombs; i += 2) {
            lEven = lEven + combL[std::size_t(i)].process(input);
            rEven = rEven + combR[std::size_t(i)].process(input);
            lOdd = lOdd + combL[std::size_t(i + 1)].process(input);
            rOdd = rOdd + combR[std::size_t(i + 1)].process(input);
        }
        double l = lEven + lOdd;
        double r = rEven + rOdd;

        for (int i = 0; i < NumAllpasses; ++i) {
            l = allpassL[std::size_t(i)].process(l);
            r = allpassR[std::size_t(i)].process(r);
        }

        outL[k] = float(double(inL[k]) * double(dry) + (double(wet2) * r + double(wet1) * l) * double(wet_));
        outR[k] = float(double(dry) * double(inR[k]) + double(wet_) * (l * double(wet2) + r * double(wet1)));
    }
}

// 0x4BE410
void Revmodel::update()
{
    wet1 = float((double(width) + 1.0) * 0.5 * double(wet));
    wet2 = float(0.5 * (1.0 - double(width)) * double(wet));
    roomsize1 = roomsize;
    damp1 = damp;
    gain = 0.015f;
    for (int i = 0; i < NumCombs; ++i) {
        combL[std::size_t(i)].setFeedback(roomsize1);
        combR[std::size_t(i)].setFeedback(roomsize1);
    }
    for (int i = 0; i < NumCombs; ++i) {
        combL[std::size_t(i)].setDamp(damp1);
        combR[std::size_t(i)].setDamp(damp1);
    }
}

// 0x4BE4C0
void Revmodel::setRoomSize(float v)
{
    roomsize = float(double(v) * double(0.28f) + double(0.7f));
    update();
}

// 0x4BE4E0
double Revmodel::getRoomSize() const
{
    return (double(roomsize) - double(0.7f)) * double(3.5714285f);
}

// 0x4BE4F0
void Revmodel::setDamp(float v)
{
    damp = float(double(v) * double(0.4f));
    update();
}

// 0x4BE520
void Revmodel::setWet(float v)
{
    wet = float(double(v) * 3.0);
    update();
}

// 0x4BE550
void Revmodel::setWidth(float v)
{
    width = v;
    update();
}

} // namespace med
