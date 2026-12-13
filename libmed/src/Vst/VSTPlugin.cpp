// VSTPlugin: an FXPlugin over a VST 2 AEffect (vstplugin.cpp in MED).
#include "Vst/VSTPlugin.h"

#include "Vst/VstHost.h"
#include "med/BigEndianStream.h"
#include "med/VSTPluginProxy.h"

#include <cstddef>
#include <cstring>

namespace med {

// 0x4D4E20
VSTPlugin::VSTPlugin(const std::string& name, const std::string& path) : pluginName(name) {
    vstGlobalsAddRef();
    dllPath = path;
    resumed = false;
    editorWindow = {};
    editorChildHandle = nullptr;
    effect = nullptr;
    editorPosX = -1000;
    editorPosY = -1000;

    // One SharedLibrary per DLL path, shared by every instance: the first
    // instance loads it and resolves the entry point; later ones only call
    // the entry again. The refcount only counts instances whose AEffect was
    // created.
    VstGlobals& g = vstGlobals();
    PluginEntryProc entry = nullptr;
    {
        std::lock_guard<std::recursive_mutex> lock(g.lock);
        auto it = g.entryProcs.find(dllPath);
        if (it != g.entryProcs.end()) entry = it->second;
    }
    if (!entry) {
        auto lib = std::make_unique<SharedLibrary>();
        if (lib->load(dllPath)) {
            entry = reinterpret_cast<PluginEntryProc>(lib->resolve("VSTPluginMain"));
            if (!entry) entry = reinterpret_cast<PluginEntryProc>(lib->resolve("main"));
            if (entry) {
                effect = vstCallPluginMain(entry);
                if (effect) {
                    std::lock_guard<std::recursive_mutex> lock(g.lock);
                    g.libraries[dllPath] = std::move(lib);
                    g.entryProcs[dllPath] = entry;
                    g.libRefCount[dllPath] = 1;
                }
            }
            // Otherwise unloaded and deleted with `lib`.
        }
        // MED leaked the QLibrary when load() failed; here it is freed.
    } else {
        effect = vstCallPluginMain(entry);
        if (effect) {
            std::lock_guard<std::recursive_mutex> lock(g.lock);
            ++g.libRefCount[dllPath];
        }
    }

    if (effect) AEffect_dispatch(effect, effOpen, 0, 0, nullptr, 0.0f);
    sampleRate = 44100.0f;
    if (effect) {
        initialState = getState();
        std::lock_guard<std::recursive_mutex> lock(g.lock);
        g.effectMap[effect] = this;
    }
}

// 0x4D6ED0
VSTPlugin::~VSTPlugin() {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    if (editorWindow.window) {
        if (isEditorOpen()) showEditor(false);
        // MED only cleared its QPointers here (a hidden container was
        // already deleted on close); the port releases what is left.
        if (editorWindow.window) {
            int x = editorPosX, y = editorPosY;
            vstUi().destroyEditorWindow(editorWindow, x, y);
        }
        editorWindow = {};
    }
    if (effect) {
        AEffect_dispatch(effect, effClose, 0, 0, nullptr, 0.0f);
        VstGlobals& g = vstGlobals();
        std::unique_ptr<SharedLibrary> lib;
        {
            std::lock_guard<std::recursive_mutex> glock(g.lock);
            auto rc = g.libRefCount.find(dllPath);
            if (rc != g.libRefCount.end()) {
                --rc->second;
                if (rc->second <= 0) {
                    g.libRefCount.erase(rc);
                    auto li = g.libraries.find(dllPath);
                    if (li != g.libraries.end()) {
                        lib = std::move(li->second);
                        g.libraries.erase(li);
                    }
                    g.entryProcs.erase(dllPath);
                }
            }
            g.effectMap.erase(effect);
        }
        if (lib) lib->unload();
    }
    proxy.reset();
    vstGlobalsRelease();
}

// 0x4D69F0
std::string VSTPlugin::name() const { return pluginName; }

// 0x4D55F0
void VSTPlugin::setSampleRate(float sr) {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    sampleRate = sr;
    AEffect_dispatch(effect, effSetSampleRate, 0, 0, nullptr, sr);
}

// 0x4D52A0
void VSTPlugin::restart() {
    if (resumed) {
        suspend();
        resume();
    }
}

// 0x4D5260
int32_t VSTPlugin::latency() const { return effect ? effect->initialDelay : 0; }

// 0x4D5240
void* VSTPlugin::editorHandle() const { return editorChildHandle; }

// 0x4D5690: the container exists and is visible.
bool VSTPlugin::isEditorOpen() const {
    return editorWindow.window && vstUi().isEditorWindowVisible(editorWindow);
}

// 0x4D56B0
void VSTPlugin::resume() {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    if (!resumed) {
        AEffect_dispatch(effect, effMainsChanged, 0, 1, nullptr, 0.0f);
        resumed = true;
    }
}

// 0x4D5750
void VSTPlugin::suspend() {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    if (resumed) {
        AEffect_dispatch(effect, effMainsChanged, 0, 0, nullptr, 0.0f);
        resumed = false;
    }
}

// 0x4D5280 (no null check: a VSTPlugin without AEffect never leaves createPlugin)
int32_t VSTPlugin::numInputs() const { return effect->numInputs; }

// 0x4D5290
int32_t VSTPlugin::numOutputs() const { return effect->numOutputs; }

// 0x4D5550
void VSTPlugin::setBlockSize(int32_t frames) {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    AEffect_dispatch(effect, effSetBlockSize, 0, frames, nullptr, 0.0f);
}

// 0x4D64E0
void VSTPlugin::sendMidiEvent(const VstMidiEvent* ev) {
    if (!effect || ev->type != kVstMidiType) return;
    std::lock_guard<std::recursive_mutex> lock(midiLock);
    pendingMidi.push_back(*ev);
}

// 0x4D5270
void VSTPlugin::unk52() {}

// 0x4D6790
void VSTPlugin::process(int32_t pos, float** in, float** out, int32_t frames) {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    // MED stored the int32 into the low dword and 0 into the high dword.
    samplePos = int64_t(uint32_t(pos));
    if (!in || !out) return;

    std::lock_guard<std::recursive_mutex> mlock(midiLock);
    // VstEvents { numEvents, reserved, events[n], nullptr }, zeroed. MED sized
    // the QByteArray 4 * n + 28 (32-bit); the port sizes it for its pointers.
    const size_t n = pendingMidi.size();
    const size_t bytes = offsetof(VstEvents, events) + (n + 1) * sizeof(VstEvent*);
    eventsBuffer.assign(bytes < sizeof(VstEvents) ? sizeof(VstEvents) : bytes, 0);
    VstEvents* evs = reinterpret_cast<VstEvents*>(eventsBuffer.data());
    evs->numEvents = VstInt32(n);
    for (size_t i = 0; i < n; ++i) evs->events[i] = reinterpret_cast<VstEvent*>(&pendingMidi[i]);
    evs->events[n] = nullptr;
    // Sent every block, even with no events.
    AEffect_dispatch(effect, effProcessEvents, 0, 0, evs, 0.0f);
    AEffect_processReplacing(effect, in, out, frames);
    pendingMidi.clear();
}

// 0x4D4A80
std::vector<char> VSTPlugin::getState() {
    if (!effect) return {};
    std::lock_guard<std::recursive_mutex> lock(processLock);
    BigEndianStream s;
    s.writeQString(kVstProviderType);
    s.writeQString(pluginName);
    if (isEditorOpen()) {
        int x = editorPosX, y = editorPosY;
        if (vstUi().editorWindowPos(editorWindow, x, y)) {
            editorPosX = x;
            editorPosY = y;
        }
    }
    s.writeQPoint(editorPosX, editorPosY);
    if (effect->flags & effFlagsProgramChunks) {
        s << true;
        for (VstInt32 index = 0; index < 2; ++index) {
            void* data = nullptr;
            const VstIntPtr size = AEffect_dispatch(effect, effGetChunk, index, 0, &data, 0.0f);
            if (data && size > 0)
                s.writeQByteArray(data, size_t(size));
            else
                s.writeQByteArray(nullptr, 0);
        }
    } else {
        s << false;
        if (effect->getParameter) {
            s << int32_t(effect->numParams);
            for (VstInt32 i = 0; i < effect->numParams; ++i) {
                const float v = effect->getParameter(effect, i);
                s << v;  // 8-byte double (Qt 4.6 DoublePrecision)
            }
        } else {
            s << int32_t(0);
        }
    }
    const std::vector<uint8_t>& d = s.data();
    return std::vector<char>(d.begin(), d.end());
}

// 0x4D5900
bool VSTPlugin::setState(const std::vector<char>& state) {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    // MED indexed state[0] unchecked (a debug-STL assert on an empty blob).
    if (state.empty()) return false;
    BigEndianStream s(state);
    std::string type, name;
    s.readQString(type);
    if (type != kVstProviderType) return false;
    s.readQString(name);
    if (name != pluginName) return false;

    const bool wasOpen = isEditorOpen();
    if (isEditorOpen()) showEditor(false);
    s.readQPoint(editorPosX, editorPosY);
    bool isChunk = false;
    s >> isChunk;
    if (isChunk) {
        static uint8_t empty = 0;
        for (VstInt32 index = 0; index < 2; ++index) {
            std::vector<uint8_t> chunk;
            s.readQByteArray(chunk);
            AEffect_dispatch(effect, effSetChunk, index, VstIntPtr(chunk.size()),
                             chunk.empty() ? &empty : chunk.data(), 0.0f);
        }
    } else {
        int32_t n = 0;
        s >> n;
        for (int32_t i = 0; i < n; ++i) {
            float v = 0.0f;
            s >> v;
            if (effect->setParameter && i < effect->numParams) effect->setParameter(effect, i, v);
        }
    }
    if (wasOpen) showEditor(true);
    return true;
}

// 0x4D5530 ("setProxyPointer")
void VSTPlugin::setParentWindow(void* p) { parent = p; }

// 0x4D5250: always nullptr; MED never returned what +72 stored (kept).
void* VSTPlugin::parentWindow() const { return nullptr; }

// 0x4D57F0: 25 Hz from the editor window. Follows the plugin window's size
// (plugins that resize themselves without audioMasterSizeWindow).
void VSTPlugin::idle() {
    if (!effect || !isEditorOpen()) return;
    if (editorWindow.nativeHost && editorWindow.window) {
        void* child = vstUi().nativeChildWindow(editorWindow.nativeHost);
        int w = 0, h = 0;
        if (child && vstUi().nativeWindowSize(child, w, h) && (w != hostWidth || h != hostHeight)) {
            hostWidth = w;
            hostHeight = h;
            vstUi().resizeEditorWindow(editorWindow, w, h, w <= 400 ? 400 : w, h + 32);
        }
    }
    AEffect_dispatch(effect, effEditIdle, 0, 0, nullptr, 0.0f);
}

// 0x4D2120
VstIntPtr VSTPlugin::hostCallback(VstInt32 opcode, VstInt32 index, VstIntPtr value, void* /*ptr*/, float /*opt*/) {
    if (opcode == audioMasterGetTime) {
        if (sampleRate <= 0.0f) sampleRate = 44100.0f;
        const double inv = 1.0 / sampleRate;
        std::memset(&timeInfo, 0, sizeof(timeInfo));
        const double pos = double(samplePos);
        timeInfo.flags = 0x702;  // Playing | NanosValid | PpqPosValid | TempoValid
        timeInfo.samplePos = pos;
        timeInfo.sampleRate = sampleRate;
        timeInfo.tempo = 120.0;
        // Fixed 120 BPM: ppq = 120 * seconds / 60.
        timeInfo.ppqPos = 120.0 * pos * (0.01666666666666667 * inv);
        timeInfo.nanoSeconds = pos * (inv * 1000000000.0);
        return reinterpret_cast<VstIntPtr>(&timeInfo);
    }
    if (opcode == audioMasterSizeWindow) {
        if (editorWindow.nativeHost) {
            hostWidth = index;
            hostHeight = VstInt32(value);
            vstUi().resizeEditorWindow(editorWindow, index, int(value), index <= 400 ? 400 : index, int(value) + 32);
        }
        return 1;
    }
    return 0;
}

// 0x4D6AD0
void VSTPlugin::showEditor(bool show) {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    if (!effect) return;
    if (show) {
        if (!editorWindow.window) {
            // MED: VSTWidget container (parent = parentWindow(), i.e. none),
            // hidden; host QWidget at (0, 32); title = effGetProductString.
            editorWindow = vstUi().createEditorWindow(*this, parentWindow(), editorTitle());
            if (!editorWindow.window) return;  // no UI installed
        }
        if (!vstUi().isEditorWindowVisible(editorWindow)) {
            proxy = std::make_unique<VSTPluginProxy>(this);
            int w = 0, h = 0;
            editorChildHandle = editorAttach(editorWindow.nativeHost, w, h);
            if (editorChildHandle) {
                if (w > 0 && h > 0) {
                    hostWidth = w;
                    hostHeight = h;
                    vstUi().resizeEditorWindow(editorWindow, w, h, w <= 400 ? 400 : w, h + 32);
                }
            } else {
                // VSTPluginProxy::buildGenericEditor 0x4CC1D0: the UI builds
                // the parameter rows from presets().
                vstUi().refreshEditorControls(editorWindow);
            }
            const bool placed = editorPosX != -1000 && editorPosY != -1000;
            vstUi().showEditorWindow(editorWindow, placed ? editorPosX : -1000, placed ? editorPosY : -1000);
        } else {
            // Already open: MED only activated it.
            vstUi().showEditorWindow(editorWindow, -1000, -1000);
        }
        return;
    }

    editorChildHandle = nullptr;
    if (!editorWindow.window) return;
    AEffect_dispatch(effect, effEditClose, 0, 0, nullptr, 0.0f);
    int x = editorPosX, y = editorPosY;
    vstUi().destroyEditorWindow(editorWindow, x, y);
    editorPosX = x;
    editorPosY = y;
    editorWindow = {};
    proxy.reset();
}

// Part of 0x4D6AD0: effGetProductString into a 256-byte buffer (the window
// title; empty if the plugin gives none).
std::string VSTPlugin::editorTitle() {
    char buf[256] = {};
    AEffect_dispatch(effect, effGetProductString, 0, 0, buf, 0.0f);
    buf[255] = 0;
    return buf;
}

// Part of 0x4D6AD0: effEditOpen on the host area; the plugin's window is
// GetWindow(host, GW_CHILD); its effEditGetRect size, at least 100 x 100.
void* VSTPlugin::editorAttach(void* nativeParent, int& width, int& height) {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    width = 0;
    height = 0;
    // added by ui-vst-midi: no native window to give (a platform where the
    // program has none, e.g. Wayland): no effEditOpen, the generic editor.
    if (!nativeParent) return editorChildHandle = nullptr;
    AEffect_dispatch(effect, effEditOpen, 0, 0, nativeParent, 0.0f);
    editorChildHandle = vstUi().nativeChildWindow(nativeParent);
    if (editorChildHandle) {
        ERect* r = nullptr;
        AEffect_dispatch(effect, effEditGetRect, 0, 0, &r, 0.0f);
        if (r) {
            width = r->right - r->left;
            height = r->bottom - r->top;
            if (width < 100) width = 100;
            if (height < 100) height = 100;
        }
    }
    return editorChildHandle;
}

// VSTWidget's destructor (0x4C6EE0, ui.vst) when the user closed the window:
// effEditClose unless showEditor(false) already sent it. The position is not
// remembered (MED only saved it in showEditor(false) and getState).
void VSTPlugin::editorClosed(int /*x*/, int /*y*/) {
    std::lock_guard<std::recursive_mutex> lock(processLock);
    if (effect) AEffect_dispatch(effect, effEditClose, 0, 0, nullptr, 0.0f);
    editorChildHandle = nullptr;
    editorWindow = {};
    proxy.reset();
}

VSTPluginProxy& VSTPlugin::presets() {
    if (!proxy) proxy = std::make_unique<VSTPluginProxy>(this);
    return *proxy;
}

}  // namespace med
