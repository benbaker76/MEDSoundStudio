// A small base for VST 2 plugins built on libmed's own AEffect declarations
// (libmed/src/Vst/aeffect.h: Steinberg's SDK is not in the tree and not
// redistributable). Enough for the effects MED shipped and that are rebuilt
// here (plugins/): parameters with names / displays / labels, one program,
// opaque chunks, replacing and accumulating process.
//
// A plugin derives from Vst2Plugin, fills Info in its constructor and
// overrides what it needs; MED_VST2_PLUGIN(Class) defines the entry point
// (VSTPluginMain, and "main" as the old hosts looked it up).
#pragma once

#include "Vst/aeffect.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace medvst {

// Opcodes beyond those libmed's aeffect.h names (VST 2.4 values).
enum : VstInt32 {
    opSetProgramName = 4,
    opGetProgramName = 5,
    opGetParamLabel = 6,
    opSetBlockSize = 11,
    opCanBeAutomated = 26,
    opGetPlugCategory = 35,
    opGetEffectName = 45,
    opGetVendorString = 47,
    opGetVendorVersion = 49,
    opCanDo = 51,
    opGetVstVersion = 58,
};
enum : VstInt32 {
    flagHasEditor = 1 << 0,
    flagCanMono = 1 << 3,
    flagCanReplacing = 1 << 4,
    flagProgramChunks = 1 << 5,
    categoryEffect = 1,
};

inline void Copy(char* dst, const std::string& s, size_t max)
{
    if (!dst)
        return;
    const size_t n = std::min(s.size(), max - 1);
    std::memcpy(dst, s.data(), n);
    dst[n] = 0;
}

// The VST SDK's display helpers as the old plugins were built with them
// (AudioEffect::float2string / long2string / dB2string, from Freeverb2.dll):
// float2string fills 8 characters, the integer part then a point and as
// many truncated decimals as fit ("0.839999", "-4.43697"); long2string is
// "%7d"; dB2string is "  -oo   " for 0, else float2string of 20 log10.
inline std::string Float2String(float value)
{
    double x = value;
    const bool neg = x < 0.0;
    if (neg)
        x = -x;
    if ((neg && x > 9999999.0) || (!neg && x > 99999999.0))
        return "Huge!  ";
    // the integer part, its digits from the last, while they fit
    double ip = std::floor(x);
    std::string digits(1, char('0' + int(std::fmod(ip, 10.0))));
    int used = (neg ? 1 : 0) + 2;   // the sign, a digit and the point
    for (ip /= 10.0; ip >= 1.0 && used < 8; ip /= 10.0, ++used)
        digits.insert(digits.begin(), char('0' + int(std::fmod(ip, 10.0))));
    std::string out = (neg ? "-" : "") + digits;
    if (used < 8) {
        const int n = 8 - used;
        double f = std::fmod(x, 1.0) * std::pow(10.0, n);
        std::string frac(size_t(n), '0');
        for (int i = n - 1; i >= 0; --i) {
            if (f > 0.0) {
                frac[size_t(i)] = char('0' + int(std::fmod(f, 10.0)));
                f /= 10.0;
            }
        }
        out += "." + frac;
    }
    return out;
}

inline std::string Long2String(long value)
{
    if (value >= 100000000)
        return "Huge!  ";
    char b[32];
    std::snprintf(b, sizeof b, "%7ld", value);
    return b;
}

inline std::string DbString(float gain)
{
    if (gain <= 0.0f)
        return "  -oo   ";
    return Float2String(float(20.0 * std::log10(double(gain))));
}

class Vst2Plugin {
public:
    struct Info {
        VstInt32 uniqueId = 0;
        VstInt32 version = 1;
        int numParams = 0;
        int numInputs = 2, numOutputs = 2;
        int initialDelay = 0;   // latency in samples
        VstInt32 flags = flagCanReplacing;
        std::string effectName, vendor, product, programName = "Default";
        VstInt32 vendorVersion = 1;
        std::vector<std::string> canDo;   // "1in2out" ...
    };

    explicit Vst2Plugin(audioMasterCallback)
    {
        std::memset(&effect_, 0, sizeof effect_);
        effect_.magic = kEffectMagic;
        effect_.object = this;
        effect_.dispatcher = Dispatch;
        effect_.process = ProcessAdd;
        effect_.processReplacing = ProcessReplace;
        effect_.setParameter = SetParam;
        effect_.getParameter = GetParam;
        effect_.numPrograms = 1;
        effect_.ioRatio = 1.0f;
    }
    virtual ~Vst2Plugin() = default;

    // After the derived constructor filled info.
    AEffect* Effect()
    {
        effect_.numParams = info.numParams;
        effect_.numInputs = info.numInputs;
        effect_.numOutputs = info.numOutputs;
        effect_.flags = info.flags;
        effect_.uniqueID = info.uniqueId;
        effect_.version = info.version;
        effect_.initialDelay = info.initialDelay;
        return &effect_;
    }

protected:
    Info info;
    float sampleRate = 44100.0f;
    int blockSize = 1024;

    virtual void setParameter(int index, float value) = 0;
    virtual float getParameter(int index) = 0;
    virtual std::string parameterName(int index) = 0;
    virtual std::string parameterDisplay(int index) = 0;
    virtual std::string parameterLabel(int) { return {}; }
    // replacing: out = result; else out += result
    virtual void process(float** in, float** out, int frames, bool replacing) = 0;
    virtual void sampleRateChanged() {}
    virtual void resume() {}
    virtual void suspend() {}
    // Chunks (info.flags has flagProgramChunks).
    virtual std::vector<unsigned char> getChunk() { return {}; }
    virtual void setChunk(const unsigned char*, size_t) {}

private:
    static Vst2Plugin* Self(AEffect* e) { return static_cast<Vst2Plugin*>(e->object); }

    static VstIntPtr VSTCALLBACK Dispatch(AEffect* e, VstInt32 op, VstInt32 index, VstIntPtr value, void* ptr,
                                          float opt)
    {
        Vst2Plugin* p = Self(e);
        char* s = static_cast<char*>(ptr);
        switch (op) {
        case effOpen: return 0;
        case effClose: delete p; return 0;
        case effSetProgram: return 0;
        case effGetProgram: return 0;
        case opSetProgramName: if (s) p->info.programName = s; return 0;
        case opGetProgramName: Copy(s, p->info.programName, 24); return 0;
        case effGetProgramNameIndexed: if (index != 0) return 0; Copy(s, p->info.programName, 24); return 1;
        case opGetParamLabel: Copy(s, p->parameterLabel(index), 9); return 0;   // 8 characters (kVstMaxParamStrLen)
        case effGetParamDisplay: Copy(s, p->parameterDisplay(index), 9); return 0;
        case effGetParamName: Copy(s, p->parameterName(index), 32); return 0;
        case effSetSampleRate: p->sampleRate = opt > 0 ? opt : 44100.0f; p->sampleRateChanged(); return 0;
        case opSetBlockSize: p->blockSize = int(value); return 0;
        case effMainsChanged: if (value) p->resume(); else p->suspend(); return 0;
        case effGetChunk: {
            if (!(p->info.flags & flagProgramChunks) || !ptr)
                return 0;
            p->chunk_ = p->getChunk();
            *static_cast<void**>(ptr) = p->chunk_.data();
            return VstIntPtr(p->chunk_.size());
        }
        case effSetChunk:
            if ((p->info.flags & flagProgramChunks) && ptr && value > 0)
                p->setChunk(static_cast<const unsigned char*>(ptr), size_t(value));
            return 0;
        case opCanBeAutomated: return 1;
        case opGetPlugCategory: return categoryEffect;
        case opGetEffectName: Copy(s, p->info.effectName, 32); return 1;
        case opGetVendorString: Copy(s, p->info.vendor, 64); return 1;
        case effGetProductString: Copy(s, p->info.product, 64); return 1;
        case opGetVendorVersion: return p->info.vendorVersion;
        case opCanDo:
            if (s)
                for (const std::string& c : p->info.canDo)
                    if (c == s)
                        return 1;
            return 0;
        case opGetVstVersion: return 2300;
        default: return 0;
        }
    }
    static void VSTCALLBACK ProcessAdd(AEffect* e, float** in, float** out, VstInt32 n)
    {
        Self(e)->process(in, out, int(n), false);
    }
    static void VSTCALLBACK ProcessReplace(AEffect* e, float** in, float** out, VstInt32 n)
    {
        Self(e)->process(in, out, int(n), true);
    }
    static void VSTCALLBACK SetParam(AEffect* e, VstInt32 i, float v)
    {
        if (i >= 0 && i < Self(e)->info.numParams)
            Self(e)->setParameter(int(i), std::clamp(v, 0.0f, 1.0f));
    }
    static float VSTCALLBACK GetParam(AEffect* e, VstInt32 i)
    {
        return (i >= 0 && i < Self(e)->info.numParams) ? Self(e)->getParameter(int(i)) : 0.0f;
    }

    AEffect effect_;
    std::vector<unsigned char> chunk_;
};

} // namespace medvst

#if defined(_WIN32)
#define MED_VST2_EXPORT extern "C" __declspec(dllexport)
#else
#define MED_VST2_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// The entry point(s): a new Class(host)->Effect().
#define MED_VST2_PLUGIN(Class)                                                     \
    MED_VST2_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)               \
    {                                                                              \
        if (host && !host(nullptr, 1 /* audioMasterVersion */, 0, 0, nullptr, 0)) \
            return nullptr;                                                        \
        return (new Class(host))->Effect();                                        \
    }
