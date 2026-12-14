// Freeverb2: Jezar's Freeverb 2.02 (Dreampoint, May 2000), the reverb MED
// SoundStudio shipped in its vst folder as Freeverb2.dll (32-bit only),
// rebuilt as a 64-bit VST 2 plugin for Windows, Linux and macOS.
//
// Freeverb's algorithm and its 1.x source were released by Jezar into the
// public domain. 2.02 was released as a binary; this is it rebuilt from
// that binary: the same seven parameters in the same order with the same
// scaling, displays and defaults (MED songs keep a mix group's plugin by
// name and its parameter values, so they load unchanged), the same unique
// id ('JzR2'), and the same signal path:
//
//   (L + R) / 2 (0 when frozen)
//     -> predelay (up to 1/2 s)
//     -> one-pole lowpass -> highpass (the lowpassed signal minus a lowpass of it)
//     -> 8 parallel combs per side (input gain 0.1, damped feedback)
//     -> 4 series allpasses per side (Schroeder, gain 0.5)
//     -> wet * 4, + dry * 2
//
// Kept as 2.02 had it: "Room size" at the top freezes the reverb (feedback
// 1, input muted); getParameter of Lowpass returns its coefficient, not the
// value set (so a host that reads it back drifts it, as with the original);
// the predelay is kept in samples when the rate changes.
#include "../common/Vst2Plugin.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

// a denormal (exponent bits zero) read as 0, as 2.02's comb / allpass / filters
inline float Flush(float v)
{
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    return (bits & 0x7F800000u) ? v : 0.0f;
}

struct Comb {
    float feedback = 0.84f;
    float gain = 0.1f;   // the input's
    std::vector<float> buf;
    float store = 0.0f;
    float damp1 = 0.2f, damp2 = 0.8f;
    int idx = 0;

    void init(int size)
    {
        buf.assign(size_t(size), 0.0f);
        setDamp(0.2f);
    }
    void setDamp(float v)
    {
        damp1 = v;
        damp2 = 1.0f - v;
    }
    void mute()
    {
        std::fill(buf.begin(), buf.end(), 0.0f);
        store = 0.0f;
    }
    float process(float in)
    {
        float& b = buf[size_t(idx)];
        const float out = Flush(b);
        store = Flush(damp1 * store + out * damp2);
        b = in * gain + store * feedback;
        if (++idx >= int(buf.size()))
            idx = 0;
        return out;
    }
};

struct Allpass {
    float feedback = 0.5f;
    float scale = 0.75f;   // 1 - feedback^2
    std::vector<float> buf;
    int idx = 0;

    void init(int size)
    {
        buf.assign(size_t(size), 0.0f);
        scale = 1.0f - feedback * feedback;
    }
    void mute() { std::fill(buf.begin(), buf.end(), 0.0f); }
    float process(float in)
    {
        float& b = buf[size_t(idx)];
        const float bo = Flush(b);
        const float out = bo * scale - in * feedback;
        b = bo * feedback + in;
        if (++idx >= int(buf.size()))
            idx = 0;
        return out;
    }
};

// Jezar's tunings (44.1 kHz samples), the right side 23 longer.
constexpr std::array<int, 8> kCombTuning = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
constexpr std::array<int, 4> kAllpassTuning = {225, 341, 441, 556};
constexpr int kStereoSpread = 23;
constexpr int kPredelayMax = 48000;   // 0x2EE00 bytes: 1/2 s at 96 kHz

class Freeverb2 final : public medvst::Vst2Plugin {
public:
    explicit Freeverb2(audioMasterCallback host) : Vst2Plugin(host)
    {
        info.uniqueId = 0x4A7A5232;   // 'JzR2'
        info.numParams = 7;
        info.flags = medvst::flagCanMono | medvst::flagCanReplacing;
        info.effectName = "Freeverb";
        info.vendor = "Dreampoint";
        info.product = "Freeverb";
        info.programName = "Default";
        info.canDo = {"1in1out", "2in2out", "1in2out"};
        for (int i = 0; i < 8; ++i) {
            combL[size_t(i)].init(kCombTuning[size_t(i)]);
            combR[size_t(i)].init(kCombTuning[size_t(i)] + kStereoSpread);
        }
        for (int i = 0; i < 4; ++i) {
            allpassL[size_t(i)].init(kAllpassTuning[size_t(i)]);
            allpassR[size_t(i)].init(kAllpassTuning[size_t(i)] + kStereoSpread);
        }
        predelayBuf.assign(kPredelayMax, 0.0f);
        mute();
        setParameter(4, 0.0f);   // highpass off
        setParameter(3, 1.0f);   // lowpass open
    }

protected:
    void setParameter(int index, float v) override
    {
        switch (index) {
        case 0: {   // room size: comb feedback 0.7 .. 1 (1: freeze)
            const float fb = v * 0.30000001f + 0.69999999f;
            for (int i = 0; i < 8; ++i)
                combL[size_t(i)].feedback = combR[size_t(i)].feedback = fb;
            break;
        }
        case 1:     // damping
            for (int i = 0; i < 8; ++i) {
                combL[size_t(i)].setDamp(v / 2.5f);
                combR[size_t(i)].setDamp(v / 2.5f);
            }
            break;
        case 2:     // predelay: up to half a second, in samples
            predelay = std::min(kPredelayMax, int(int64_t(double(sampleRate) * v / 2.0)));
            clearPredelay();
            break;
        case 3:     // lowpass coefficient
            lpA = v * 0.95999998f + 0.039999999f;
            lpB = 1.0f - lpA;
            break;
        case 4:     // highpass (the lowpass subtracted)
            hpA = v / 2.0f;
            hpB = 1.0f - hpA;
            break;
        case 5: wet = v * 4.0f; break;
        case 6: dry = v + v; break;
        default: break;
        }
    }

    float getParameter(int index) override
    {
        switch (index) {
        case 0: return (combL[0].feedback - 0.69999999f) / 0.30000001f;
        case 1: return combL[0].damp1 * 2.5f;
        case 2: return float(predelay) / sampleRate + float(predelay) / sampleRate;
        case 3: return lpA;   // (2.02 returned the coefficient)
        case 4: return hpA + hpA;
        case 5: return wet / 4.0f;
        case 6: return dry / 2.0f;
        default: return 0.0f;
        }
    }

    std::string parameterName(int index) override
    {
        static const char* const names[7] = {"Room size", "Damping", "Predelay", "Lowpass",
                                             "Highpass", "Wet level", "Dry level"};
        return index >= 0 && index < 7 ? names[index] : "";
    }

    std::string parameterDisplay(int index) override
    {
        using namespace medvst;
        switch (index) {
        case 0: return combL[0].feedback == 1.0f ? "Freeze" : Float2String(combL[0].feedback);
        case 1: return Long2String(long(int64_t(combL[0].damp1 * 250.0)));
        case 2: return Long2String(long(int64_t(float(1000 * predelay) / sampleRate)));
        case 3: return Long2String(long(int64_t(100.0 - double((lpA - 0.039999999f) / 0.0096000005f))));
        case 4: return Long2String(long(int64_t(hpA * 200.0)));
        case 5: return DbString(wet);
        case 6: return DbString(dry);
        default: return {};
        }
    }

    std::string parameterLabel(int index) override
    {
        switch (index) {
        case 0: return "size";
        case 2: return "msec";
        case 5: case 6: return "dB";
        default: return "%";
        }
    }

    void resume() override { mute(); }

    void process(float** in, float** out, int frames, bool replacing) override
    {
        const float inGain = combL[0].feedback == 1.0f ? 0.0f : 0.5f;   // frozen: inputs muted
        const float* inL = in[0];
        const float* inR = in[1];
        float* outL = out[0];
        float* outR = out[1];
        for (int i = 0; i < frames; ++i) {
            // predelay (at 0: the sample before)
            float& slot = predelayBuf[size_t(predelayPos)];
            const float pre = slot;
            slot = (inR[i] + inL[i]) * inGain;
            if (++predelayPos >= predelay)
                predelayPos = 0;
            lp = Flush(lpB * lp + pre * lpA);
            hp = Flush(hpB * hp + lp * hpA);
            const float x = lp - hp;
            float l = 0.0f, r = 0.0f;
            for (int c = 0; c < 8; ++c) {
                l += combL[size_t(c)].process(x);
                r += combR[size_t(c)].process(x);
            }
            for (int a = 0; a < 4; ++a) {
                l = allpassL[size_t(a)].process(l);
                r = allpassR[size_t(a)].process(r);
            }
            const float yl = l * wet + dry * inL[i];
            const float yr = r * wet + dry * inR[i];
            if (replacing) {
                outL[i] = yl;
                outR[i] = yr;
            } else {
                outL[i] += yl;
                outR[i] += yr;
            }
        }
    }

private:
    void clearPredelay()
    {
        const int n = std::min(kPredelayMax, int(sampleRate) / 2);
        std::fill(predelayBuf.begin(), predelayBuf.begin() + std::max(0, n), 0.0f);
    }

    // 2.02's mute: the predelay cleared; unless frozen the filters and the
    // combs and allpasses too
    void mute()
    {
        clearPredelay();
        if (combL[0].feedback == 1.0f)
            return;
        hp = lp = 0.0f;
        for (int i = 0; i < 8; ++i) {
            combL[size_t(i)].mute();
            combR[size_t(i)].mute();
        }
        for (int i = 0; i < 4; ++i) {
            allpassL[size_t(i)].mute();
            allpassR[size_t(i)].mute();
        }
    }

    std::array<Comb, 8> combL, combR;
    std::array<Allpass, 4> allpassL, allpassR;
    std::vector<float> predelayBuf;
    int predelay = 0, predelayPos = 0;
    float lpA = 1.0f, lpB = 0.0f, hpA = 0.0f, hpB = 1.0f;
    float lp = 0.0f, hp = 0.0f;
    float wet = 1.0f, dry = 0.0f;
};

} // namespace

MED_VST2_PLUGIN(Freeverb2)
