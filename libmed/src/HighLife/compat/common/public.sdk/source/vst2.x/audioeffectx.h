// Our own stand-in for the VST 2.4 SDK's AudioEffect / AudioEffectX (the
// SDK is not redistributable and is not in the tree). It provides only the
// subset the discoDSP HighLife engine (third_party/highlife) uses, with the
// SDK's names so HighLife's sources compile unchanged, on top of libmed's own
// AEffect / opcode declarations (Vst/aeffect.h). Nothing here talks to a
// host: MED embedded CHighLife with audioMaster = 0 (CHighLife ctor
// 0x40D280) and called it directly (med/HighLife.h).
#pragma once

#include "Vst/aeffect.h"

#include <cstring>

#ifndef DECLARE_VST_DEPRECATED
#define DECLARE_VST_DEPRECATED(identifier) identifier
#endif

// ---- the pin / host declarations HighLife names beyond Vst/aeffect.h ----------
// opcodes the editor sends a hosted plugin (VST SDK 2.4 values; libmed's
// aeffect.h names the ones its host uses)
enum : VstInt32 {
    effGetProgramName = 5,
    effGetEffectName = 45,
};

enum VstPinPropertiesFlags : VstInt32 {
    kVstPinIsActive = 1 << 0,
    kVstPinIsStereo = 1 << 1,
    kVstPinUseSpeaker = 1 << 2,
};

struct VstPinProperties {
    char label[64];
    VstInt32 flags;
    VstInt32 arrangementType;
    char shortLabel[8];
    char future[48];
};

class AEffEditor;

// ---- AudioEffect (SDK audioeffect.h subset) -----------------------------------
class AudioEffect {
public:
    AudioEffect(audioMasterCallback audioMaster, VstInt32 numPrograms, VstInt32 numParams);
    virtual ~AudioEffect();
    AudioEffect(const AudioEffect&) = delete;
    AudioEffect& operator=(const AudioEffect&) = delete;

    virtual void setParameter(VstInt32 index, float value) { (void)index; (void)value; }
    virtual float getParameter(VstInt32 index) { (void)index; return 0.0f; }
    virtual void setParameterAutomated(VstInt32 index, float value);

    AEffect* getAeffect() { return &cEffect; }
    void setEditor(AEffEditor* e);
    virtual AEffEditor* getEditor() { return editor; }

    virtual VstIntPtr dispatcher(VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt);

    virtual void open() {}
    virtual void close() {}
    virtual void suspend() {}
    virtual void resume() {}
    virtual void setSampleRate(float rate) { sampleRate = rate; }
    virtual void setBlockSize(VstInt32 size) { blockSize = size; }
    virtual float getSampleRate() { return sampleRate; }
    virtual VstInt32 getBlockSize() { return blockSize; }

    virtual void DECLARE_VST_DEPRECATED(process)(float** inputs, float** outputs, VstInt32 sampleFrames)
    {
        (void)inputs; (void)outputs; (void)sampleFrames;
    }
    virtual void processReplacing(float** inputs, float** outputs, VstInt32 sampleFrames) = 0;

    virtual VstInt32 getProgram() { return curProgram; }
    virtual void setProgram(VstInt32 program) { curProgram = program; }
    virtual void setProgramName(char* name) { (void)name; }
    virtual void getProgramName(char* name) { if (name) *name = 0; }
    virtual void getParameterLabel(VstInt32 index, char* label) { (void)index; if (label) *label = 0; }
    virtual void getParameterDisplay(VstInt32 index, char* text) { (void)index; if (text) *text = 0; }
    virtual void getParameterName(VstInt32 index, char* text) { (void)index; if (text) *text = 0; }
    virtual VstInt32 getChunk(void** data, bool isPreset = false) { (void)data; (void)isPreset; return 0; }
    virtual VstInt32 setChunk(void* data, VstInt32 byteSize, bool isPreset = false)
    {
        (void)data; (void)byteSize; (void)isPreset; return 0;
    }

    virtual void setUniqueID(VstInt32 iD) { cEffect.uniqueID = iD; }
    virtual void setNumInputs(VstInt32 inputs) { cEffect.numInputs = inputs; }
    virtual void setNumOutputs(VstInt32 outputs) { cEffect.numOutputs = outputs; }
    virtual void canProcessReplacing(bool state = true);
    virtual void programsAreChunks(bool state = true);
    virtual void setInitialDelay(VstInt32 delay) { cEffect.initialDelay = delay; }

    // Host interface: there is no host (audioMaster = 0).
    virtual VstInt32 getMasterVersion();
    virtual void beginEdit(VstInt32 index) { (void)index; }
    virtual void endEdit(VstInt32 index) { (void)index; }

protected:
    audioMasterCallback audioMaster = nullptr;
    AEffEditor* editor = nullptr;
    float sampleRate = 44100.0f;
    VstInt32 blockSize = 1024;
    VstInt32 numPrograms = 0;
    VstInt32 numParams = 0;
    VstInt32 curProgram = 0;
    AEffect cEffect;
};

// ---- AudioEffectX (SDK audioeffectx.h subset) ---------------------------------
class AudioEffectX : public AudioEffect {
public:
    AudioEffectX(audioMasterCallback audioMaster, VstInt32 numPrograms, VstInt32 numParams)
        : AudioEffect(audioMaster, numPrograms, numParams)
    {
    }

    virtual bool getProgramNameIndexed(VstInt32 category, VstInt32 index, char* text)
    {
        (void)category; (void)index; (void)text; return false;
    }
    virtual bool canParameterBeAutomated(VstInt32 index) { (void)index; return true; }
    virtual VstInt32 getNumAutomatableParameters() { return numParams; }
    virtual bool getVendorString(char* text) { (void)text; return false; }
    virtual bool getEffectName(char* name) { (void)name; return false; }
    virtual bool getProductString(char* text) { (void)text; return false; }
    virtual VstInt32 canDo(char* text) { (void)text; return 0; }
    virtual VstInt32 processEvents(VstEvents* events) { (void)events; return 0; }
    virtual bool getOutputProperties(VstInt32 index, VstPinProperties* properties)
    {
        (void)index; (void)properties; return false;
    }

    virtual void isSynth(bool state = true);
    virtual void DECLARE_VST_DEPRECATED(wantEvents)(VstInt32 filter = 1) { (void)filter; }
    // No host: no time info (HighLife then uses 120 BPM).
    virtual VstTimeInfo* getTimeInfo(VstInt32 filter) { (void)filter; return nullptr; }
};
