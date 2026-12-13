// Minimal VST 2.4 host-side declarations (aeffect.h / aeffectx.h compatible
// layout), written for MED's VST host (0x4C3000-0x4DA000). Only what MED
// uses: the AEffect struct, the opcodes it sends and answers, VstEvents /
// VstMidiEvent and VstTimeInfo. Global namespace, SDK names, so plugin ABI
// and any later use of the real SDK agree.
//
// Offsets are the 32-bit ones MED.exe was built for (checked against the
// code: flags +36, initialDelay +48, uniqueID +72, version +76; VstTimeInfo
// at VSTPlugin+104 is 88 bytes, flags at +84).
#pragma once

#include <cstdint>

#if defined(_WIN32)
#define VSTCALLBACK __cdecl
#else
#define VSTCALLBACK
#endif

using VstInt32 = int32_t;
using VstIntPtr = intptr_t;

struct AEffect;

using audioMasterCallback = VstIntPtr(VSTCALLBACK*)(AEffect* effect, VstInt32 opcode, VstInt32 index,
                                                    VstIntPtr value, void* ptr, float opt);
using AEffectDispatcherProc = VstIntPtr(VSTCALLBACK*)(AEffect* effect, VstInt32 opcode, VstInt32 index,
                                                      VstIntPtr value, void* ptr, float opt);
using AEffectProcessProc = void(VSTCALLBACK*)(AEffect* effect, float** inputs, float** outputs,
                                              VstInt32 sampleFrames);
using AEffectProcessDoubleProc = void(VSTCALLBACK*)(AEffect* effect, double** inputs, double** outputs,
                                                    VstInt32 sampleFrames);
using AEffectSetParameterProc = void(VSTCALLBACK*)(AEffect* effect, VstInt32 index, float parameter);
using AEffectGetParameterProc = float(VSTCALLBACK*)(AEffect* effect, VstInt32 index);

// 'VstP'
inline constexpr VstInt32 kEffectMagic = 0x56737450;

struct AEffect {
    VstInt32 magic;                            // +0  kEffectMagic
    AEffectDispatcherProc dispatcher;          // +4
    AEffectProcessProc process;                // +8  deprecated accumulating process
    AEffectSetParameterProc setParameter;      // +12
    AEffectGetParameterProc getParameter;      // +16
    VstInt32 numPrograms;                      // +20
    VstInt32 numParams;                        // +24
    VstInt32 numInputs;                        // +28
    VstInt32 numOutputs;                       // +32
    VstInt32 flags;                            // +36 VstAEffectFlags
    VstIntPtr resvd1;                          // +40
    VstIntPtr resvd2;                          // +44
    VstInt32 initialDelay;                     // +48
    VstInt32 realQualities;                    // +52
    VstInt32 offQualities;                     // +56
    float ioRatio;                             // +60
    void* object;                              // +64
    void* user;                                // +68
    VstInt32 uniqueID;                         // +72
    VstInt32 version;                          // +76
    AEffectProcessProc processReplacing;       // +80
    AEffectProcessDoubleProc processDoubleReplacing; // +84
    char future[56];                           // +88
};

enum VstAEffectFlags : VstInt32 {
    effFlagsHasEditor = 1 << 0,
    effFlagsCanReplacing = 1 << 4,
    effFlagsProgramChunks = 1 << 5,            // MED: state/preset as two chunks (0x20)
    effFlagsIsSynth = 1 << 8,
    effFlagsNoSoundInStop = 1 << 9,
    effFlagsCanDoubleReplacing = 1 << 12,
};

// Dispatcher opcodes MED sends.
enum AEffectOpcodes : VstInt32 {
    effOpen = 0,
    effClose = 1,
    effSetProgram = 2,
    effGetProgram = 3,
    effGetParamDisplay = 7,
    effGetParamName = 8,
    effSetSampleRate = 10,
    effSetBlockSize = 11,
    effMainsChanged = 12,
    effEditGetRect = 13,
    effEditOpen = 14,
    effEditClose = 15,
    effEditIdle = 19,
    effGetChunk = 23,
    effSetChunk = 24,
    effProcessEvents = 25,
    effGetProgramNameIndexed = 29,
    effGetProductString = 48,
};

// audioMaster opcodes MED answers (vstHostCallback 0x4C4BE0, VSTPlugin::hostCallback 0x4D2120).
enum AudioMasterOpcodes : VstInt32 {
    audioMasterVersion = 1,
    audioMasterGetTime = 7,
    audioMasterSizeWindow = 15,
    audioMasterGetVendorString = 32,
    audioMasterGetProductString = 33,
    audioMasterGetVendorVersion = 34,
    audioMasterVendorSpecific = 35,
};

struct ERect {
    int16_t top, left, bottom, right;
};

enum VstEventTypes : VstInt32 {
    kVstMidiType = 1,
    kVstSysExType = 6,
};

struct VstEvent {
    VstInt32 type;
    VstInt32 byteSize;
    VstInt32 deltaFrames;
    VstInt32 flags;
    char data[16];
};

// 32 bytes (QList<VstMidiEvent> nodes in VSTPlugin+40).
struct VstMidiEvent {
    VstInt32 type;             // +0  kVstMidiType
    VstInt32 byteSize;         // +4
    VstInt32 deltaFrames;      // +8
    VstInt32 flags;            // +12
    VstInt32 noteLength;       // +16
    VstInt32 noteOffset;       // +20
    char midiData[4];          // +24
    char detune;               // +28
    char noteOffVelocity;      // +29
    char reserved1;            // +30
    char reserved2;            // +31
};

struct VstEvents {
    VstInt32 numEvents;
    VstIntPtr reserved;
    VstEvent* events[2];       // variable length
};

enum VstTimeInfoFlags : VstInt32 {
    kVstTransportChanged = 1,
    kVstTransportPlaying = 1 << 1,
    kVstNanosValid = 1 << 8,
    kVstPpqPosValid = 1 << 9,
    kVstTempoValid = 1 << 10,
};

// 88 bytes. MED fills samplePos, sampleRate, nanoSeconds, ppqPos, tempo
// (fixed 120) and flags 0x702 = Playing | NanosValid | PpqPosValid | TempoValid.
struct VstTimeInfo {
    double samplePos;          // +0
    double sampleRate;         // +8
    double nanoSeconds;        // +16
    double ppqPos;             // +24
    double tempo;              // +32
    double barStartPos;        // +40
    double cycleStartPos;      // +48
    double cycleEndPos;        // +56
    VstInt32 timeSigNumerator; // +64
    VstInt32 timeSigDenominator; // +68
    VstInt32 smpteOffset;      // +72
    VstInt32 smpteFrameRate;   // +76
    VstInt32 samplesToNextClock; // +80
    VstInt32 flags;            // +84
};

static_assert(sizeof(VstMidiEvent) == 32);
static_assert(sizeof(VstTimeInfo) == 88);
