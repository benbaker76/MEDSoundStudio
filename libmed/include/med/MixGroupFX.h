// MixGroupFX (0x1910C = 102668 bytes, MixGroup::fx at +0): a mix group's
// effects: the Freeverb reverb (effect type 3) and the chain of VST effect
// plugins (effect type 4) created through the FXEngine (vst module).
//
// The plugin chain is run under pluginLock (MED's CRITICAL_SECTION +102520);
// the UI thread adds / removes plugins while the audio thread renders.
#pragma once

#include "med/Revmodel.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace med {

class MixGroup;
class FXEngine;   // vst  med/FXEngine.h (fxengine_ref / fxengine_unref)
class FXPlugin;   // vst  med/FXEngine.h

class MixGroupFX {
public:
    // 0x45BC00: owner = group; the four work buffers resized to 4096 floats;
    // fxEngine = fxengine_ref(); samplePos = 0.
    explicit MixGroupFX(MixGroup* owner);
    // 0x45B0D0: under the lock: suspends (vf+32) the resumed plugins and
    // deletes (vf+68) all of them; fxengine_unref(); frees the buffers.
    // (0x45B4C0 MixGroupFX::destroyOwned is unique_ptr<MixGroupFX>::reset.)
    ~MixGroupFX();
    MixGroupFX(const MixGroupFX&) = delete;
    MixGroupFX& operator=(const MixGroupFX&) = delete;

    // 0x45AB60 (forEachPlugin_vf8): under the lock calls plugin vtable +8 on
    // every plugin (MixGroupList::releaseBuffers: the plugins' "close /
    // release buffers" call; the vst module names that slot).
    void forEachPluginRelease();
    // 0x45BD60: effect type 3. Room size from the owner's delayMs (+90):
    // <= 300 ms: ms / 600 (0.0016666667), else (ms - 300) * 0.00071428571 + 0.5,
    // clamped to [0, 0.9]; setRoomSize when it moved by more than 0.01.
    // int32 interleaved -> bufL / bufR (float), processReplace in place with
    // wet = 1 / (1 << owner->echoLevel), dry = 1 - wet, back to int32 (_ftol).
    void processReverb(int32_t* stereoBuf, unsigned frames);
    // 0x45C030: effect type 4. int32 interleaved -> float * (1 / 32767);
    // under the lock runs the chain with ping-pong buffers; per slot
    // (re)sets sample rate (vf+4), block size (vf+44), resumes (vf+28) when
    // needed, then processReplacing (vf+56) with samplePos; back to int32;
    // samplePos += frames. Empty (null) slots still swap the ping-pong
    // buffers, as in MED.
    void processPlugins(int32_t* stereoBuf, int frames);
    // 0x45E640: creates the plugin by name through fxEngine (vf+12); under
    // the lock appends it with zeroed slot state. Returns its slot or -1.
    int addPlugin(const std::string& name);
    // 0x46C490 (symbols: PluginHost::addInstance): as addPlugin, but the plugin is restored from a state chunk (fxEngine->restorePlugin, vf+16). Implemented in src/Formats/MixGroupFX_PluginState.cpp.  // added by io-mmd
    int32_t addPluginFromState(const std::vector<char>& state);  // added by io-mmd

    MixGroup* owner = nullptr;                           // +0
    FXEngine* fxEngine = nullptr;                        // +4 (reference counted by the vst module)
    Revmodel reverb;                                     // +8 (102416 bytes)
    std::vector<float> bufL;                             // +102424
    std::vector<float> bufR;                             // +102448
    std::vector<float> bufL2;                            // +102472 (plugin chain ping-pong)
    std::vector<float> bufR2;                            // +102496
    mutable std::recursive_mutex pluginLock;             // +102520 CRITICAL_SECTION
    std::vector<std::unique_ptr<FXPlugin>> plugins;      // +102544 (null slots allowed)
    std::vector<int32_t> slotSampleRate;                 // +102568 rate the slot was set up for
    std::vector<int32_t> slotResumed;                    // +102592
    std::vector<int32_t> slotInitialised;                // +102616
    std::vector<int32_t> slotBlockSize;                  // +102640
    int32_t samplePos = 0;                               // +102664 running sample position for processReplacing
};

} // namespace med
