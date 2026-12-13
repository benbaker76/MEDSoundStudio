// VST host plumbing (vsthost.cpp in MED): audioMaster callbacks, null-safe
// AEffect calls, the per-DLL library sharing globals.
#include "Vst/VstHost.h"

#include "Vst/VSTPlugin.h"
#include "med/Paths.h"

#include <cstring>

namespace med {

// DC9E78
int32_t g_vstSteinbergMode = 0;

namespace {

int32_t g_vstGlobalsRef = 0;                 // DC9E84
std::unique_ptr<VstGlobals> g_vstGlobals;    // DC9E68..DC9E74
std::mutex g_vstGlobalsRefLock;              // new: the refcount itself

}  // namespace

VstGlobals& vstGlobals() {
    // Outside an addRef/release pair MED's hashes did not exist; the port
    // creates them on demand instead of dereferencing null.
    if (!g_vstGlobals) g_vstGlobals = std::make_unique<VstGlobals>();
    return *g_vstGlobals;
}

// 0x4C6D00
void vstGlobalsAddRef() {
    std::lock_guard<std::mutex> g(g_vstGlobalsRefLock);
    if (g_vstGlobalsRef == 0 && !g_vstGlobals) g_vstGlobals = std::make_unique<VstGlobals>();
    ++g_vstGlobalsRef;
}

// 0x4CE470
void vstGlobalsRelease() {
    std::lock_guard<std::mutex> g(g_vstGlobalsRefLock);
    if (--g_vstGlobalsRef == 0) g_vstGlobals.reset();
}

// 0x4C4B90: GetModuleFileNameA cut after the last '\\', cached. The port
// takes util's getExecutableDir (same trailing separator).
const std::string& getExeDirectory() {
    static const std::string dir = [] {
        const std::u8string u = getExecutableDir().u8string();
        std::string s(u.begin(), u.end());
        if (!s.empty() && s.back() != '/' && s.back() != '\\') {
#if defined(_WIN32)
            s += '\\';
#else
            s += '/';
#endif
        }
        return s;
    }();
    return dir;
}

namespace {

// String answers: strcpy into the plugin's buffer, return 1. MED did not
// test ptr; the port does not write through null.
VstIntPtr copyString(void* ptr, const char* s) {
    if (ptr) std::strcpy(static_cast<char*>(ptr), s);
    return 1;
}

}  // namespace

// 0x4C4BE0
VstIntPtr VSTCALLBACK vstHostCallback(AEffect* /*e*/, VstInt32 opcode, VstInt32 /*index*/, VstIntPtr /*value*/,
                                      void* ptr, float /*opt*/) {
    switch (opcode) {
    case audioMasterVersion:
        return 2400;
    case audioMasterGetVendorString:
        return copyString(ptr, g_vstSteinbergMode ? "Steinberg Media Technologies" : "RBF Software");
    case audioMasterGetProductString:
        return copyString(ptr, g_vstSteinbergMode ? "Nuendo" : "MED Sound Studio");
    case audioMasterGetVendorVersion:
        return g_vstSteinbergMode != 0 ? 2048 : 256;
    case audioMasterVendorSpecific:
        if (g_vstSteinbergMode) {
            // A Steinberg host handshake some plugins (e.g. Steinberg's own)
            // send: ptr -> { uint32 magic 0xB38C4E3A, ..., +16 char* name,
            // +20 uint32* key }. The offsets are MED's 32-bit ones; on a
            // 64-bit build the two pointers are taken from pointer-sized
            // slots 4 and 5 (unverified: no 64-bit plugin of that kind seen).
            if (!ptr || *static_cast<const uint32_t*>(ptr) != 0xB38C4E3Au) return 0;
            uint8_t* p = static_cast<uint8_t*>(ptr);
            void* keyPtr;
            void* namePtr;
            if constexpr (sizeof(void*) == 4) {
                std::memcpy(&keyPtr, p + 20, sizeof(void*));
                std::memcpy(&namePtr, p + 16, sizeof(void*));
            } else {
                std::memcpy(&keyPtr, p + 5 * sizeof(void*), sizeof(void*));
                std::memcpy(&namePtr, p + 4 * sizeof(void*), sizeof(void*));
            }
            if (keyPtr) {
                uint32_t* k = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(keyPtr) + 4);
                *k ^= 0x0B6840CAu;
            }
            if (namePtr) std::strcpy(static_cast<char*>(namePtr), "Steinberg");
        }
        return 1;
    default:
        return 0;
    }
}

// 0x4D34F0
VstIntPtr VSTCALLBACK vstAudioMasterCallback(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value,
                                             void* ptr, float opt) {
    VSTPlugin* plugin = nullptr;
    {
        VstGlobals& g = vstGlobals();
        std::lock_guard<std::recursive_mutex> lock(g.lock);
        auto it = g.effectMap.find(e);
        if (it != g.effectMap.end()) plugin = it->second;
    }
    // MED called VSTPlugin::hostCallback with this == nullptr for an effect
    // not registered yet (inside VSTPluginMain, or a probe); it returned 0.
    VstIntPtr result = plugin ? plugin->hostCallback(opcode, index, value, ptr, opt) : 0;
    if (!result) return vstHostCallback(e, opcode, index, value, ptr, opt);
    return result;
}

// 0x4D0DC0
AEffect* vstCallPluginMain(PluginEntryProc entry) {
    if (entry) return entry(vstAudioMasterCallback);
    return nullptr;
}

// 0x4C4E50: only the effect is checked, not its dispatcher.
VstIntPtr AEffect_dispatch(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt) {
    if (e) return e->dispatcher(e, opcode, index, value, ptr, opt);
    return 0;
}

// 0x4C4EF0
void AEffect_setParameter(AEffect* e, VstInt32 index, float value) {
    if (e && e->setParameter) e->setParameter(e, index, value);
}

// 0x4C4F70
float AEffect_getParameter(AEffect* e, VstInt32 index) {
    if (!e || !e->getParameter) return 0.0f;
    return e->getParameter(e, index);
}

// 0x4C5010: without effFlagsCanReplacing the outputs are zeroed (up to
// numOutputs, stopping at the first null channel) and the accumulating
// process() is called.
void AEffect_processReplacing(AEffect* e, float** in, float** out, VstInt32 frames) {
    if (!e) return;
    if (e->flags & effFlagsCanReplacing) {
        e->processReplacing(e, in, out, frames);
        return;
    }
    for (VstInt32 ch = 0; ch < e->numOutputs; ++ch) {
        float* o = out[ch];
        if (!o) break;
        for (VstInt32 i = 0; i < frames; ++i) *o++ = 0.0f;
    }
    e->process(e, in, out, frames);
}

}  // namespace med
