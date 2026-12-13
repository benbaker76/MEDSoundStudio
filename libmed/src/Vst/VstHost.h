// VST host plumbing (vsthost.cpp in MED): the audioMaster callbacks, the
// null-safe AEffect call wrappers, the per-DLL library sharing globals and
// the Steinberg-mode flag. Private to the vst module.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "Vst/SharedLibrary.h"
#include "Vst/aeffect.h"

namespace med {

class VSTPlugin;

// VSTPluginMain / main.
using PluginEntryProc = AEffect*(VSTCALLBACK*)(audioMasterCallback host);

// B61E28: provider type id, first QString of every state blob; also the
// name of the default plugin folder beside the program (<exeDir>VST).
inline constexpr char kVstProviderType[] = "VST";

// DC9E78: when set the host identifies as Steinberg Nuendo (some plugins
// only run there). Persisted as VSTSteinbergMode.
extern int32_t g_vstSteinbergMode;

// The four heap QHash globals of 0x4C6D00, keyed by DLL path, created with
// the first VSTPlugin / VSTPluginProvider and freed with the last.
struct VstGlobals {
    std::unordered_map<std::string, PluginEntryProc> entryProcs;                 // DC9E68
    std::unordered_map<AEffect*, VSTPlugin*> effectMap;                          // DC9E6C
    std::unordered_map<std::string, int32_t> libRefCount;                        // DC9E70
    std::unordered_map<std::string, std::unique_ptr<SharedLibrary>> libraries;   // DC9E74
    // New: MED had no lock (plugins are created on the UI thread, but
    // vstAudioMasterCallback reads effectMap from the audio thread too).
    std::recursive_mutex lock;
};
VstGlobals& vstGlobals();

// 0x4C6D00: ++g_vstGlobalsRef (DC9E84), create the globals on first use.
void vstGlobalsAddRef();
// 0x4CE470: --g_vstGlobalsRef, free them at zero.
void vstGlobalsRelease();

// 0x4C4B90: directory of the running program with a trailing separator
// (GetModuleFileNameA with the file name cut; cached).
const std::string& getExeDirectory();

// 0x4C4BE0: instance-independent audioMaster answers:
//   1  Version            2400
//   32 GetVendorString    "RBF Software"   (Steinberg mode: "Steinberg Media Technologies")
//   33 GetProductString   "MED Sound Studio" (Steinberg mode: "Nuendo")
//   34 GetVendorVersion   256              (Steinberg mode: 2048)
//   35 VendorSpecific     1; in Steinberg mode only if ptr->[0] == 0xB38C4E3A
//                         (then ptr->[20]->[4] ^= 0x0B6840CA, strcpy(ptr->[16], "Steinberg")), else 0
//   anything else 0. String answers strcpy into ptr and return 1.
VstIntPtr VSTCALLBACK vstHostCallback(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value,
                                      void* ptr, float opt);
// 0x4D34F0: the audioMasterCallback given to every plugin:
// VSTPlugin::hostCallback of effectMap[e] (null before the plugin is
// registered, e.g. during VSTPluginMain / the probe: returns 0); when that
// returns 0, vstHostCallback. (MED's QHash::operator[] inserted a null entry
// for unknown effects; the port uses find.)
VstIntPtr VSTCALLBACK vstAudioMasterCallback(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value,
                                             void* ptr, float opt);

// 0x4D0DC0: entry ? entry(vstAudioMasterCallback) : nullptr.
AEffect* vstCallPluginMain(PluginEntryProc entry);

// Null-safe AEffect calls (e or the function pointer null -> 0 / no-op).
// 0x4C4E50
VstIntPtr AEffect_dispatch(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt);
// 0x4C4EF0
void AEffect_setParameter(AEffect* e, VstInt32 index, float value);
// 0x4C4F70
float AEffect_getParameter(AEffect* e, VstInt32 index);
// 0x4C5010: flags & effFlagsCanReplacing -> processReplacing; else zero the
// outputs and call the accumulating process.
void AEffect_processReplacing(AEffect* e, float** in, float** out, VstInt32 frames);

}  // namespace med
