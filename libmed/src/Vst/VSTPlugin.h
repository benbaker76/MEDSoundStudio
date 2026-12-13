// VSTPlugin: an FXPlugin over a VST 2 AEffect (vftable B623A4, 192 bytes in
// MED). Private to the vst module: everything else uses med/FXPlugin.h.
//
// State blob (getState 0x4D4A80 / setState 0x4D5900), BigEndianStream
// (QDataStream Qt_4_6), stored by the core in songs:
//   QString "VST" (provider type), QString pluginName, QPoint editorPos,
//   bool isChunk, then
//     isChunk: QByteArray effGetChunk(index 0), QByteArray effGetChunk(index 1)
//     else:    int32 n (= numParams, 0 if no getParameter), n x `<< float`
//              (8-byte doubles, see med/BigEndianStream.h)
// isChunk = flags & effFlagsProgramChunks. setState requires "VST" and the
// same plugin name, closes an open editor, applies, reopens it.
//
// Threads: the audio thread calls process(); the UI thread the editor
// functions; MIDI may come from either. processLock (+60) guards the
// AEffect calls, midiLock (+64) the MIDI queue (both recursive QMutex).
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "med/FXPlugin.h"
#include "med/VstUi.h"
#include "Vst/aeffect.h"

namespace med {

class VSTPluginProxy;

class VSTPlugin : public FXPlugin, public VstEditorClient {
public:
    // 0x4D4E20: vstGlobalsAddRef; library shared per DLL path through
    // vstGlobals() (load + resolve "VSTPluginMain" or "main" on first use,
    // refcount++ after); effect = vstCallPluginMain(entry); effOpen;
    // sampleRate 44100; initialState = getState(); effectMap[effect] = this.
    VSTPlugin(const std::string& name, const std::string& dllPath);
    // 0x4D6ED0 (dtor), 0x4D7180 (scalar deleting): closes the editor,
    // effClose, library refcount-- (unload at zero), effectMap.erase,
    // vstGlobalsRelease.
    ~VSTPlugin() override;

    // --- FXPlugin, in vtable order ---
    // +0 0x4D69F0
    std::string name() const override;
    // +4 0x4D55F0: locked; sampleRate = sr; effSetSampleRate(10, opt = sr).
    void setSampleRate(float sampleRate) override;
    // +8 0x4D52A0: if resumed: suspend(); resume().
    void restart() override;
    // +12 0x4D5260 ("initialDelay"): effect ? effect->initialDelay : 0.
    int32_t latency() const override;
    // +16 0x4D5240: editorChildHandle (+32).
    void* editorHandle() const override;
    // +20 0x4D6AD0: locked. show: create the window through vstUi() (parent =
    // parentWindow(), title = editorTitle()), the VSTPluginProxy, attach the
    // editor (or the generic panel), restore editorPos, show. hide: effEditClose,
    // remember the position, destroy the window and the proxy.
    void showEditor(bool show) override;
    // +24 0x4D5690: the container exists and is visible.
    bool isEditorOpen() const override;
    // +28 0x4D56B0: locked; if !resumed effMainsChanged(12, 1).
    void resume() override;
    // +32 0x4D5750: locked; if resumed effMainsChanged(12, 0).
    void suspend() override;
    // +36 0x4D5280
    int32_t numInputs() const override;
    // +40 0x4D5290
    int32_t numOutputs() const override;
    // +44 0x4D5550: locked; effSetBlockSize(11, value = frames).
    void setBlockSize(int32_t frames) override;
    // +48 0x4D64E0 ("queueMidiEvent"): if effect and ev->type == kVstMidiType,
    // under midiLock append a copy to pendingMidi.
    void sendMidiEvent(const VstMidiEvent* ev) override;
    // +52 0x4D5270: empty.
    void unk52() override;
    // +56 0x4D6790: locked; samplePos = pos (high dword 0: MED stored the
    // int32 sign-less into the int64); if in && out: under midiLock build
    // VstEvents {numEvents, reserved 0, events..., nullptr} in eventsBuffer,
    // effProcessEvents(25), AEffect_processReplacing, clear the queue.
    void process(int32_t samplePos, float** in, float** out, int32_t frames) override;
    // +60 0x4D4A80: empty vector if no effect.
    std::vector<char> getState() override;
    // +64 0x4D5900
    bool setState(const std::vector<char>& state) override;
    // +72 0x4D5530 ("setProxyPointer"): parent (+100).
    void setParentWindow(void* parent) override;
    // +76 0x4D5250: returns nullptr (MED never returned +100; kept).
    void* parentWindow() const override;
    // +80 0x4D57F0: if the editor is open: follow the plugin child window's
    // size (vstUi().nativeWindowSize) resizing host and container (w >= 400,
    // h + 32); effEditIdle(19).
    void idle() override;

    // 0x4D2120: per-instance audioMaster handler, reached through
    // vstAudioMasterCallback. GetTime (7): fills timeInfo (samplePos,
    // sampleRate (44100 if <= 0), nanoSeconds = pos * 1e9 / sr, ppqPos =
    // 120 * pos * (1/60 / sr), tempo 120, flags 0x702) and returns it.
    // SizeWindow (15): host = index x value, container = max(index,400) x
    // (value+32); returns 1. Anything else 0, and vstAudioMasterCallback then
    // asks vstHostCallback. Called with this == nullptr for unknown effects
    // in MED (returns 0): the port's caller checks instead.
    VstIntPtr hostCallback(VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt);

    AEffect* aeffect() const { return effect; }
    std::recursive_mutex& processMutex() { return processLock; }

    // --- VstEditorClient (split out of showEditor / idle; no MED address) ---
    std::string editorTitle() override;
    void* editorAttach(void* nativeParent, int& width, int& height) override;
    void editorIdle() override { idle(); }
    void editorClosed(int x, int y) override;
    VSTPluginProxy& presets() override;

private:
    AEffect* effect = nullptr;                 // +4
    std::string dllPath;                       // +8  QString
    std::string pluginName;                    // +12 QString
    float sampleRate = 44100.0f;               // +16
    int64_t samplePos = 0;                     // +24
    void* editorChildHandle = nullptr;         // +32 HWND of the plugin's editor window
    bool resumed = false;                      // +36
    std::vector<VstMidiEvent> pendingMidi;     // +40 QList<VstMidiEvent>; +44 QVector<VstEvent*>
                                               //     is rebuilt per process() in eventsBuffer
    VstEditorWindow editorWindow;              // +48 QPointer<VSTWidget>, +52 QPointer<QWidget> host
    std::unique_ptr<VSTPluginProxy> proxy;     // +56
    mutable std::recursive_mutex processLock;  // +60
    std::recursive_mutex midiLock;             // +64
    int32_t editorPosX = -1000;                // +68 QPoint; -1000,-1000 = never placed
    int32_t editorPosY = -1000;                // +72
    std::vector<char> initialState;            // +76 getState() right after effOpen
    void* parent = nullptr;                    // +100 QPointer<QObject>
    VstTimeInfo timeInfo{};                    // +104 (88 bytes)
    std::vector<uint8_t> eventsBuffer;         // new: VstEvents block (MED: a QByteArray per call)
    int32_t hostWidth = 0;                     // new: size last given to the host area (MED asked
    int32_t hostHeight = 0;                    //      QWidget::size of +52 in idle())
};

}  // namespace med
