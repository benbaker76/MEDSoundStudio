// A mix group's effects: Freeverb and the VST effect chain (med/MixGroupFX.h).
#include "med/MixGroupFX.h"

#include "med/FXEngine.h"
#include "med/FXPlugin.h"
#include "med/MixGroup.h"

#include "MixMath.h"

#include <cmath>
#include <cstring>

namespace med {

// 0x45BC00
MixGroupFX::MixGroupFX(MixGroup* owner_)
    : owner(owner_)
{
    bufL.resize(0x1000, 0.0f);
    bufR.resize(0x1000, 0.0f);
    bufL2.resize(0x1000, 0.0f);
    bufR2.resize(0x1000, 0.0f);
    fxEngine = fxengine_ref();
    samplePos = 0;
}

// 0x45B0D0
MixGroupFX::~MixGroupFX()
{
    {
        std::lock_guard<std::recursive_mutex> lock(pluginLock);
        for (size_t i = 0; i < plugins.size(); ++i) {
            if (!plugins[i])
                continue;
            if (slotResumed[i])
                plugins[i]->suspend();
            plugins[i].reset();
        }
    }
    fxengine_unref();
}

// 0x45AB60
void MixGroupFX::forEachPluginRelease()
{
    std::lock_guard<std::recursive_mutex> lock(pluginLock);
    for (auto& p : plugins) {
        if (p)
            p->restart();
    }
}

// 0x45BD60
void MixGroupFX::processReverb(int32_t* stereoBuf, unsigned frames)
{
    if (bufL.size() < frames)
        bufL.resize(frames, 0.0f);
    if (bufR.size() < frames)
        bufR.resize(frames, 0.0f);

    // Room size from the group's delay (ms): two linear pieces meeting at
    // 300 ms = 0.5, clamped to [0, 0.9]. The clamp tests the unrounded value.
    double ms = double(owner->delayMs);
    double r;
    if (ms > 300.0)
        r = (ms - 300.0) * double(0.00071428571f) + double(0.5f);
    else
        r = ms * double(0.0016666667f);
    float room = float(r);
    if (r > double(0.89999998f))
        room = 0.89999998f;
    else if (r < 0.0)
        room = 0.0f;
    if (std::fabs(double(room) - reverb.getRoomSize()) > double(0.0099999998f))
        reverb.setRoomSize(room);

    float* l = bufL.data();
    float* rr = bufR.data();
    const int32_t* in = stereoBuf;
    for (unsigned i = 0; i < frames; ++i) {
        l[i] = float(in[0]);
        rr[i] = float(in[1]);
        in += 2;
    }

    float wet = float(1.0 / double(int32_t(1u << (owner->echoLevel & 31))));
    float dry = float(1.0 - double(wet));
    reverb.processReplace(l, rr, l, rr, long(frames), 0, dry, wet);

    int32_t* out = stereoBuf;
    for (unsigned i = 0; i < frames; ++i) {
        out[0] = mixmath::ftol(l[i]);
        out[1] = mixmath::ftol(rr[i]);
        out += 2;
    }
}

// 0x45C030
void MixGroupFX::processPlugins(int32_t* stereoBuf, int frames)
{
    size_t n = size_t(uint32_t(frames));
    if (bufL.size() < n)
        bufL.resize(n, 0.0f);
    if (bufR.size() < n)
        bufR.resize(n, 0.0f);
    if (bufL2.size() < n)
        bufL2.resize(n, 0.0f);
    if (bufR2.size() < n)
        bufR2.resize(n, 0.0f);

    constexpr double InScale = double(1.0f / 32767.0f);   // 0.000030518509 (float)
    const int32_t* in = stereoBuf;
    for (int i = 0; i < frames; ++i) {
        bufL[size_t(i)] = float(double(in[0]) * InScale);
        bufR[size_t(i)] = float(double(in[1]) * InScale);
        in += 2;
    }
    std::memset(bufL2.data(), 0, 4 * n);
    std::memset(bufR2.data(), 0, 4 * n);

    unsigned slot = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(pluginLock);
        for (slot = 0; slot < plugins.size(); ++slot) {
            // VST passes 8 channel pointers (stereo pairs repeated); even
            // slots read bufL / bufR and write bufL2 / bufR2, odd slots the
            // other way round.
            float* a0 = bufL.data();
            float* a1 = bufR.data();
            float* b0 = bufL2.data();
            float* b1 = bufR2.data();
            float* inputs[8];
            float* outputs[8];
            for (int c = 0; c < 8; c += 2) {
                inputs[c] = (slot & 1) ? b0 : a0;
                inputs[c + 1] = (slot & 1) ? b1 : a1;
                outputs[c] = (slot & 1) ? a0 : b0;
                outputs[c + 1] = (slot & 1) ? a1 : b1;
            }
            FXPlugin* p = plugins[slot].get();
            if (!p)
                continue;
            int32_t rate = owner->sampleRate;
            if (!slotInitialised[slot] || slotSampleRate[slot] != rate
                || uint32_t(slotBlockSize[slot]) < uint32_t(frames)) {
                if (slotResumed[slot]) {
                    p->suspend();
                    slotResumed[slot] = 0;
                }
                if (slotSampleRate[slot] != rate) {
                    p->setSampleRate(float(uint32_t(rate)));
                    slotSampleRate[slot] = rate;
                }
                if (uint32_t(slotBlockSize[slot]) < uint32_t(frames)) {
                    p->setBlockSize(frames);
                    slotBlockSize[slot] = frames;
                }
                slotInitialised[slot] = 1;
            }
            if (!slotResumed[slot]) {
                p->resume();
                slotResumed[slot] = 1;
            }
            p->process(samplePos, inputs, outputs, frames);
            // A mono plugin: its left output to the right too.
            if (p->numOutputs() == 1)
                std::memcpy(outputs[1], outputs[0], 4 * n);
        }
    }
    samplePos += frames;

    const float* l = (slot & 1) ? bufL2.data() : bufL.data();
    const float* r = (slot & 1) ? bufR2.data() : bufR.data();
    int32_t* out = stereoBuf;
    for (int i = 0; i < frames; ++i) {
        out[0] = mixmath::ftol(double(l[i]) * double(32767.0f));
        out[1] = mixmath::ftol(double(r[i]) * double(32767.0f));
        out += 2;
    }
}

// 0x45E640
int MixGroupFX::addPlugin(const std::string& name)
{
    FXPlugin* p = fxEngine->createPlugin(name);
    if (!p)
        return -1;
    std::lock_guard<std::recursive_mutex> lock(pluginLock);
    slotSampleRate.push_back(0);
    slotResumed.push_back(0);
    slotInitialised.push_back(0);
    slotBlockSize.push_back(0);
    plugins.emplace_back(p);
    return int(plugins.size()) - 1;
}

// 0x46C490 addPluginFromState: io-mmd's src/Formats/MixGroupFX_PluginState.cpp.

} // namespace med
