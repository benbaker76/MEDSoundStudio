// The AudioEffect / AudioEffectX stand-in HighLife derives from
// (compat/common/public.sdk/source/vst2.x/audioeffectx.h): our own minimal
// implementation, not Steinberg's. There is no host: MED created CHighLife
// with audioMaster = 0 and called it directly, so the AEffect is only filled
// for completeness and the dispatcher answers nothing.
#include "public.sdk/source/vst2.x/aeffeditor.h"

#include <cstring>

AudioEffect::AudioEffect(audioMasterCallback master, VstInt32 programs, VstInt32 params)
    : audioMaster(master), numPrograms(programs), numParams(params)
{
    std::memset(static_cast<void*>(&cEffect), 0, sizeof cEffect);
    cEffect.magic = kEffectMagic;
    cEffect.numPrograms = programs;
    cEffect.numParams = params;
    cEffect.numInputs = 1;
    cEffect.numOutputs = 2;
    cEffect.ioRatio = 1.0f;
    cEffect.object = this;
    cEffect.version = 1;
}

AudioEffect::~AudioEffect()
{
    delete editor;
}

void AudioEffect::setEditor(AEffEditor* e)
{
    editor = e;
    if (e)
        cEffect.flags |= effFlagsHasEditor;
    else
        cEffect.flags &= ~effFlagsHasEditor;
}

void AudioEffect::setParameterAutomated(VstInt32 index, float value)
{
    setParameter(index, value);
}

VstIntPtr AudioEffect::dispatcher(VstInt32, VstInt32, VstIntPtr, void*, float)
{
    return 0;
}

void AudioEffect::canProcessReplacing(bool state)
{
    if (state)
        cEffect.flags |= effFlagsCanReplacing;
    else
        cEffect.flags &= ~effFlagsCanReplacing;
}

void AudioEffect::programsAreChunks(bool state)
{
    if (state)
        cEffect.flags |= effFlagsProgramChunks;
    else
        cEffect.flags &= ~effFlagsProgramChunks;
}

VstInt32 AudioEffect::getMasterVersion()
{
    return 0;
}

void AudioEffectX::isSynth(bool state)
{
    if (state)
        cEffect.flags |= effFlagsIsSynth;
    else
        cEffect.flags &= ~effFlagsIsSynth;
}
