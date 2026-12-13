// HighLifeInstrument: the adapter over the discoDSP HighLife OSS sampler
// (MED.exe's statically linked CHighLife, 0x40D280.., sizeof 0x1007B8),
// the engine of InstrumentType::HighLife instruments (Instrument::highLife,
// +4). The upstream source sits behind this interface (pimpl); libmed sees
// only these calls, the ones MED made (analysis/out/notes_00 section 3).
//
// Chunk format, kept byte for byte so existing songs load ('HILI' instrument
// files, MMD instrument type -3): getChunk writes all 128 programs (bank)
// or only the current one (preset). Per program: the raw 116-byte HLProgram
// struct, then numZones (HLProgram+40) raw 3008-byte HLZone structs, each
// followed, per channel (HLZone+520), by numSamples (HLZone+524)
// little-endian float32. Pointer fields inside the raw structs are written
// as garbage and ignored on read. On load the sample buffers get 256 floats
// of padding on each side filled with 1e-14 anti-denormal noise.
//
// Threading: HighLife's own lock / unlock (0x40E0F0 / 0x40E100) are empty;
// MED serialised the player's noteOn / noteOff and the mixer's render under
// app().songLock. Callers do the same.
//
// Declared by core.song; the adapter's implementation lives with the
// upstream source (libmed/src/Core/HighLife*.cpp, third_party/highlife).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace med {

class HighLifeInstrument {
public:
    static constexpr int NumPrograms = 128;
    static constexpr int NumParams = 256;
    static constexpr size_t ProgramChunkSize = 116;   // raw HLProgram
    static constexpr size_t ZoneChunkSize = 3008;     // raw HLZone
    static constexpr int NumOutputs = 4;              // two stereo pairs (render)
    static constexpr int EditorWidth = 776;           // MED's HighLife editor window (HighLifeEdWClass)
    static constexpr int EditorHeight = 424;

    // new CHighLife(audioMaster = 0) (0x40D280; from Instrument 0x43E5F0 /
    // 0x43F240 / 0x43F620): AudioEffectX(128 programs, 256 params), programs
    // initialised, editor object created.
    static std::unique_ptr<HighLifeInstrument> create();
    // False while the upstream HighLife source is not in the tree: create()
    // then gives a stand-in that keeps the chunk it is given (so songs save
    // back unchanged), its parameters and program, and renders silence.
    static bool isAvailable();
    // vtable +0 (scalar deleting dtor), from Instrument::clear / setType.
    ~HighLifeInstrument();
    HighLifeInstrument(const HighLifeInstrument&) = delete;
    HighLifeInstrument& operator=(const HighLifeInstrument&) = delete;

    // --- AudioEffect virtuals MED called (SDK 2.3 vtable offsets) ---------
    void open();                                   // vtable +8
    void close();                                  // vtable +12
    void suspend();                                // vtable +16
    void resume();                                 // vtable +20
    void setSampleRate(float rate);                // vtable +24 (mixer: when |rate - getSampleRate()| > 0.001)
    void setBlockSize(int32_t frames);             // vtable +28 (mixer: at least 512, at least the slice)
    float getSampleRate() const;                   // vtable +124
    int32_t getBlockSize() const;                  // vtable +128

    void setParameter(int32_t index, float value); // vtable +40
    float getParameter(int32_t index) const;       // vtable +44
    int32_t getProgram() const;                    // vtable +52 (CHighLife+972)
    void setProgram(int32_t program);              // vtable +56
    void setProgramName(const std::string& name);  // vtable +60
    std::string getProgramName() const;            // vtable +64
    std::string getParameterLabel(int32_t index) const;    // vtable +68
    std::string getParameterDisplay(int32_t index) const;  // vtable +72
    std::string getParameterName(int32_t index) const;     // vtable +76

    // vtable +80, CHighLife::getChunk 0x40B180: the bank (isPreset false)
    // or the current program, in the format above.
    std::vector<uint8_t> getChunk(bool isPreset) const;
    // vtable +84, CHighLife::setChunk 0x40BB80 (program loader 0x415F50).
    void setChunk(const uint8_t* data, size_t size, bool isPreset);

    // --- Direct (non-virtual) calls from MED's player / mixer --------------
    // 0x416EA0 (Player::playNote 0x489C10): tag identifies the voice for noteOff (MED: the track).
    void noteOn(int note, int velocity, int tag);
    // 0x4171D0 (Player::stopTrack 0x488610, playNote, doTick 0x48AED0)
    void noteOff(int tag);
    // 0x4160A0 (Player::stop 0x488260)
    void allNotesOff();
    // 0x417440 processInternal(outs, frames, replace = 1) (Mixer::mixChannels
    // 0x481A90): outs = 4 float pointers (L, R, L, R: MED passed the two
    // output vectors below twice, each at g_mixFrameOffset), frames <= block
    // size; replacing.
    void render(float** outs, int frames);
    // The instrument's own output buffers (MED: std::vector<float> at
    // CHighLife+400 / +424, which the mixer grows to g_mixBlockFrames before
    // render and the mix channels read afterwards).
    std::vector<float>& outputBuffer(int ch);

    // MED's HighLife build also read mixer state the mixer stored into
    // CHighLife+372..+392 before each render (Mixer::mixChannels 0x481A90):
    // the mix channel table (Mixer+8), the number of channels (Mixer+8200,
    // stored twice), the 64 channels' output-buffer words, the stereo flag
    // and Mixer+75620. What upstream code reads them is not established
    // (docs: analysis/port/core-song.md, open questions); the adapter takes
    // them so the port can decide.
    struct MixContext {
        const void* channels = nullptr;      // +372 Mixer+8 (MixChannel array)
        uint32_t numChannels = 0;            // +376 / +384 Mixer+8200
        const int32_t* channelWords = nullptr;  // +380 per channel MixChannel+112, numChannels entries
        bool stereo = false;                 // +388
        int32_t mixerUnk75620 = 0;           // +392 Mixer+75620
    };
    void setMixContext(const MixContext& ctx);
    // CHighLife+976772 (a VSTi hosted by HighLife) && +976776 (active): Mixer::fillBuffer adds outputBuffer(0/1) * 32767 to the stereo output then.  // added by core-mixer
    bool hostedPluginActive() const;  // added by core-mixer

    // --- Editor (MED's HighlifeEditWindow, ui.instr 0x44A0E0 / 0x447A10:
    // vtable +116 getEditor, editor vtable +12 open(hwnd) / +16 close, open
    // flag CHighLife+396) ----------------------------------------------------
    // parentWindow: the platform's native window handle (the app's child window).
    bool openEditor(void* parentWindow);
    void closeEditor();
    bool isEditorOpen() const;
    // Editor idle / redraw tick where the platform needs one.
    void idleEditor();

private:
    HighLifeInstrument();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace med
