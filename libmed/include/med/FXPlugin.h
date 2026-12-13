// FXPlugin: the abstract effect / instrument plugin MED's core talks to
// (MixGroupFX's plugin chain, Instrument::vstPlugin for VSTi). Its only
// implementation is VSTPlugin (src/Vst/VSTPlugin.h). Vtable order is MED's
// (FXPlugin vftable B61F8C, VSTPlugin B623A4); core code calls these by
// slot, so keep it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct VstMidiEvent;  // src/Vst/aeffect.h (VST SDK name, global namespace)

namespace med {

class FXPlugin {
public:
    // 0x4D0E50
    FXPlugin() = default;
    FXPlugin(const FXPlugin&) = delete;
    FXPlugin& operator=(const FXPlugin&) = delete;

    virtual std::string name() const = 0;                       // +0
    virtual void setSampleRate(float sampleRate) = 0;           // +4
    virtual void restart() = 0;                                 // +8  suspend + resume if resumed
    virtual int32_t latency() const = 0;                        // +12 AEffect::initialDelay
    virtual void* editorHandle() const = 0;                     // +16 native child window of the open editor (HWND)
    virtual void showEditor(bool show) = 0;                     // +20 UI thread
    virtual bool isEditorOpen() const = 0;                      // +24
    virtual void resume() = 0;                                  // +28 effMainsChanged(1)
    virtual void suspend() = 0;                                 // +32 effMainsChanged(0)
    virtual int32_t numInputs() const = 0;                      // +36
    virtual int32_t numOutputs() const = 0;                     // +40
    virtual void setBlockSize(int32_t frames) = 0;              // +44
    virtual void sendMidiEvent(const VstMidiEvent* ev) = 0;     // +48 queued until the next process()
    virtual void unk52() = 0;                                   // +52 empty in VSTPlugin (0x4D5270)
    // +56 audio thread. samplePos = song frame position (VstTimeInfo); in/out
    // are numInputs()/numOutputs() channel pointers.
    virtual void process(int32_t samplePos, float** in, float** out, int32_t frames) = 0;
    virtual std::vector<char> getState() = 0;                   // +60 blob stored in songs (see VSTPlugin.h)
    virtual bool setState(const std::vector<char>& state) = 0;  // +64
    // +68 0x4D0820 (dtor), 0x4D0830 (scalar deleting)
    virtual ~FXPlugin() = default;
    virtual void setParentWindow(void* parent) = 0;             // +72 FXEngine passes the main window
    virtual void* parentWindow() const = 0;                     // +76 VSTPlugin returns nullptr (0x4D5250)
    virtual void idle() = 0;                                    // +80 editor idle, 25 Hz from the editor window's timer
};

}  // namespace med
