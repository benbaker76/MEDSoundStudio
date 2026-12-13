// Our own stand-in for the VST 2.4 SDK's AEffEditor (see audioeffectx.h
// beside it): the base class of HighLife's CHighLifeEditor.
#pragma once

#include "audioeffectx.h"

class AEffEditor {
public:
    explicit AEffEditor(AudioEffect* effect = nullptr) : effect(effect) {}
    virtual ~AEffEditor() = default;
    AEffEditor(const AEffEditor&) = delete;
    AEffEditor& operator=(const AEffEditor&) = delete;

    virtual bool getRect(ERect** rect) { if (rect) *rect = nullptr; return false; }
    virtual bool open(void* ptr) { systemWindow = ptr; return false; }
    virtual void close() { systemWindow = nullptr; }
    virtual bool isOpen() { return systemWindow != nullptr; }
    virtual void idle() {}
    AudioEffect* getEffect() { return effect; }

protected:
    AudioEffect* effect = nullptr;
    void* systemWindow = nullptr;
};
