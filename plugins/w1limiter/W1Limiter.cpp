// George Yohng's W1 Limiter, the version MED SoundStudio shipped in its vst
// folder ("George Yohng's W1 Limiter.dll", W1 1.3, 2004-2005, 32-bit only),
// rebuilt as a 64-bit VST 2 plugin for Windows, Linux and macOS.
//
// The limiter is George Yohng's own, published under the MIT licence
// (https://github.com/gyohng/w1limiter, w1fastlimiter.h, vendored here
// unchanged with its LICENSE). This file is the VST 2 plugin around it,
// with 1.3's face so MED songs that used it load unchanged:
//   * the same file name (MED keeps a plugin by its file name), unique id
//     ('4FwL'), names and three parameters: Threshold and Ceiling
//     (sqrt(0.001) + (1 - sqrt(0.001)) x^2 as gain, shown in dB), Release
//     (0.001 * 5000^x seconds, shown in ms); defaults 0 dB, 0 dB, 200 ms;
//   * 1.3 kept its state as a chunk (effFlagsProgramChunks) of tagged
//     records: a preset start, "yohng-w1limiter-1", each parameter's value
//     in its own units (the gains, the release in seconds), bypass, the
//     end. Written byte for byte as 1.3 wrote it, and read back.
// 1.3 had no adaptive release (3.0's ARC); its own editor is not rebuilt
// (MED shows its generic one). The latency is the limiter's 64 samples.
#include "../common/Vst2Plugin.h"
#include "w1fastlimiter.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

const double kMinGain = std::sqrt(0.001);

double GainOf(float x)   // Threshold / Ceiling
{
    const double xx = std::clamp(double(x), 0.0, 1.0);
    return std::max(kMinGain, kMinGain + (1.0 - kMinGain) * xx * xx);
}

double SecondsOf(float x)   // Release
{
    return 0.001 * std::pow(5.0 / 0.001, std::clamp(double(x), 0.0, 1.0));
}

// the inverses, for the chunk's values
float FromGain(double g)
{
    return float(std::sqrt(std::clamp((g - kMinGain) / (1.0 - kMinGain), 0.0, 1.0)));
}

float FromSeconds(double sec)
{
    return float(std::clamp(std::log(std::max(sec, 0.001) / 0.001) / std::log(5.0 / 0.001), 0.0, 1.0));
}

// 1.3's chunk: records of (int32 size, then size bytes: an 8-byte sample
// stamp (all FF), int32 type, int32 size again, int32 0, the data).
enum RecordType : int32_t { Preset = 2, PresetEnd = 3, AutomationFloat = 6, BypassSet = 10, PresetUid = 12 };
constexpr char kUid[] = "yohng-w1limiter-1";

void PutInt(std::vector<unsigned char>& out, int32_t v)
{
    unsigned char b[4];
    std::memcpy(b, &v, 4);   // little-endian, as 1.3 wrote it on x86
    out.insert(out.end(), b, b + 4);
}

void PutRecord(std::vector<unsigned char>& out, int32_t type, const void* data, size_t size)
{
    PutInt(out, int32_t(20 + size));
    for (int i = 0; i < 8; ++i)
        out.push_back(0xFF);   // sample stamp
    PutInt(out, type);
    PutInt(out, int32_t(20 + size));
    PutInt(out, 0);
    const auto* p = static_cast<const unsigned char*>(data);
    out.insert(out.end(), p, p + size);
}

class W1Limiter final : public medvst::Vst2Plugin {
public:
    explicit W1Limiter(audioMasterCallback host) : Vst2Plugin(host)
    {
        info.uniqueId = 0x3446774C;   // '4FwL'
        info.numParams = 3;
        info.flags = medvst::flagCanMono | medvst::flagCanReplacing | medvst::flagProgramChunks;
        info.initialDelay = W1FastLimiter::LATENCY;
        info.effectName = "W1 Limiter";
        info.vendor = "George Yohng";
        info.product = "W1 Limiter";
        info.vendorVersion = 1300;   // "1.3"
        info.programName = "Default";
        info.canDo = {"2in2out", "1in1out"};
        values[0] = 1.0f;   // 0 dB
        values[1] = 1.0f;   // 0 dB
        values[2] = float(std::log(0.2 / 0.001) / std::log(5.0 / 0.001));   // 200 ms
        update();
    }

protected:
    void setParameter(int index, float v) override
    {
        values[index] = v;
        update();
    }
    float getParameter(int index) override { return values[index]; }

    std::string parameterName(int index) override
    {
        static const char* const names[3] = {"Threshold", "Ceiling", "Release"};
        return names[index];
    }

    std::string parameterDisplay(int index) override
    {
        char b[32];
        if (index < 2) {
            std::snprintf(b, sizeof b, "%.1lfdB", 20.0 * std::log10(GainOf(values[index])));
        } else {
            const double ms = SecondsOf(values[2]) * 1000.0;
            std::snprintf(b, sizeof b, ms < 10.0 ? "%.1lfms" : "%.0lfms", ms);
        }
        return b;
    }

    std::string parameterLabel(int index) override { return index < 2 ? "Vol" : "Time"; }

    void sampleRateChanged() override { update(); }
    void resume() override { limiter.reset(); }

    void process(float** in, float** out, int frames, bool replacing) override
    {
        if (replacing) {
            limiter.process(in[0], in[1], out[0], out[1], frames);
            return;
        }
        tmpL.resize(size_t(frames));
        tmpR.resize(size_t(frames));
        limiter.process(in[0], in[1], tmpL.data(), tmpR.data(), frames);
        for (int i = 0; i < frames; ++i) {
            out[0][i] += tmpL[size_t(i)];
            out[1][i] += tmpR[size_t(i)];
        }
    }

    std::vector<unsigned char> getChunk() override
    {
        std::vector<unsigned char> out;
        const unsigned char presetByte = 0x48, zero = 0;   // (1.3 wrote 0x48 there)
        PutRecord(out, Preset, &presetByte, 1);
        PutRecord(out, PresetUid, kUid, sizeof kUid);
        const float units[3] = {float(GainOf(values[0])), float(GainOf(values[1])), float(SecondsOf(values[2]))};
        for (int32_t i = 0; i < 3; ++i) {
            unsigned char d[16] = {};
            std::memcpy(d, &i, 4);
            std::memcpy(d + 4, &units[i], 4);
            PutRecord(out, AutomationFloat, d, 16);
        }
        const int32_t bypass = 0;
        PutRecord(out, BypassSet, &bypass, 4);
        PutRecord(out, PresetEnd, &zero, 1);
        return out;
    }

    // 1.3's records (parsed as W1 3.0's legacyLoad0 walks them), each
    // value in its own units.
    void setChunk(const unsigned char* data, size_t size) override
    {
        if (size <= 4 || data[0] != 0x15)
            return;
        float v[3] = {values[0], values[1], values[2]};
        long left = long(size);
        while (left >= 4) {
            int32_t csz;
            std::memcpy(&csz, data, 4);
            if (csz > 256 || csz < 0)
                return;   // not a preset
            const unsigned char* p = data + 4;
            data += 4 + csz;
            left -= 4 + csz;
            if (left < 0)
                return;   // cut short
            if (csz < 20)
                continue;
            int32_t type;
            std::memcpy(&type, p + 8, 4);
            p += 20;
            if (type == PresetUid) {
                if (csz < 20 + 17 || std::strncmp(reinterpret_cast<const char*>(p), kUid, 17) != 0)
                    return;   // another plugin's
            } else if (type == AutomationFloat && csz >= 28) {
                int32_t index;
                float value;
                std::memcpy(&index, p, 4);
                std::memcpy(&value, p + 4, 4);
                if (index == 0 || index == 1)
                    v[index] = FromGain(value);
                else if (index == 2)
                    v[index] = FromSeconds(value);
            }
        }
        std::memcpy(values, v, sizeof values);
        update();
    }

private:
    void update()
    {
        limiter.update(GainOf(values[0]), GainOf(values[1]), SecondsOf(values[2]), double(sampleRate));
    }

    float values[3] = {};
    W1FastLimiter limiter;
    std::vector<float> tmpL, tmpR;
};

} // namespace

MED_VST2_PLUGIN(W1Limiter)
