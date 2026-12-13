// HighLifeInstrument: the adapter over discoDSP HighLife (med/HighLife.h).
//
// The upstream HighLife source is not in the tree yet, so this is the
// "not available" stand-in: it keeps what MED's callers hand it (the
// chunk, the parameters, the program, rate and block size) so instrument
// copies and song saves round-trip the HILI data byte for byte, and it
// renders silence. When the upstream source arrives, Impl wraps CHighLife
// and the chunk goes through its getChunk / setChunk (0x40B180 / 0x40BB80).
#include "med/HighLife.h"

#include <algorithm>
#include <array>

namespace med {

struct HighLifeInstrument::Impl {
    float sampleRate = 44100.0f;
    int32_t blockSize = 1024;
    int32_t program = 0;
    std::array<float, NumParams> params{};
    std::array<std::string, NumPrograms> programNames;
    // The last chunk set: the bank, or one program for a preset chunk.
    std::vector<uint8_t> bankChunk;
    std::vector<uint8_t> presetChunk;
    std::array<std::vector<float>, 2> out;
    MixContext mix;
    bool editorOpen = false;
};

bool HighLifeInstrument::isAvailable()
{
    return false;
}

HighLifeInstrument::HighLifeInstrument()
    : impl_(std::make_unique<Impl>())
{
}

HighLifeInstrument::~HighLifeInstrument() = default;

std::unique_ptr<HighLifeInstrument> HighLifeInstrument::create()
{
    return std::unique_ptr<HighLifeInstrument>(new HighLifeInstrument());
}

void HighLifeInstrument::open() {}
void HighLifeInstrument::close() {}
void HighLifeInstrument::suspend() {}
void HighLifeInstrument::resume() {}
void HighLifeInstrument::setSampleRate(float rate) { impl_->sampleRate = rate; }
void HighLifeInstrument::setBlockSize(int32_t frames) { impl_->blockSize = frames; }
float HighLifeInstrument::getSampleRate() const { return impl_->sampleRate; }
int32_t HighLifeInstrument::getBlockSize() const { return impl_->blockSize; }

void HighLifeInstrument::setParameter(int32_t index, float value)
{
    if (index >= 0 && index < NumParams)
        impl_->params[size_t(index)] = value;
}

float HighLifeInstrument::getParameter(int32_t index) const
{
    return index >= 0 && index < NumParams ? impl_->params[size_t(index)] : 0.0f;
}

int32_t HighLifeInstrument::getProgram() const { return impl_->program; }

void HighLifeInstrument::setProgram(int32_t program)
{
    if (program >= 0 && program < NumPrograms)
        impl_->program = program;
}

void HighLifeInstrument::setProgramName(const std::string& name)
{
    impl_->programNames[size_t(impl_->program)] = name;
}

std::string HighLifeInstrument::getProgramName() const
{
    return impl_->programNames[size_t(impl_->program)];
}

std::string HighLifeInstrument::getParameterLabel(int32_t) const { return {}; }
std::string HighLifeInstrument::getParameterDisplay(int32_t) const { return {}; }
std::string HighLifeInstrument::getParameterName(int32_t) const { return {}; }

// Without the engine the chunk cannot be regenerated: the one last set is
// handed back (empty when none was set, which MED's callers treat as "no
// data").
std::vector<uint8_t> HighLifeInstrument::getChunk(bool isPreset) const
{
    return isPreset ? impl_->presetChunk : impl_->bankChunk;
}

void HighLifeInstrument::setChunk(const uint8_t* data, size_t size, bool isPreset)
{
    std::vector<uint8_t> v(data, data + size);
    if (isPreset)
        impl_->presetChunk = std::move(v);
    else
        impl_->bankChunk = std::move(v);
}

void HighLifeInstrument::noteOn(int, int, int) {}
void HighLifeInstrument::noteOff(int) {}
void HighLifeInstrument::allNotesOff() {}

// Silence (replacing).
void HighLifeInstrument::render(float** outs, int frames)
{
    if (!outs || frames <= 0)
        return;
    for (int i = 0; i < NumOutputs; ++i) {
        if (outs[i])
            std::fill(outs[i], outs[i] + frames, 0.0f);
    }
}

std::vector<float>& HighLifeInstrument::outputBuffer(int ch)
{
    return impl_->out[size_t(ch & 1)];
}

void HighLifeInstrument::setMixContext(const MixContext& ctx) { impl_->mix = ctx; }

bool HighLifeInstrument::openEditor(void*) { return false; }
void HighLifeInstrument::closeEditor() { impl_->editorOpen = false; }
bool HighLifeInstrument::isEditorOpen() const { return impl_->editorOpen; }
void HighLifeInstrument::idleEditor() {}

} // namespace med
