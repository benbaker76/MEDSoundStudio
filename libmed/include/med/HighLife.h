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
// of zero padding on each side. The record layouts: src/HighLife/
// HighLifeCompat.h; the engine is upstream's 2009 HighLife, so the adapter
// converts MED's records to and from its hlf_Program / hlf_Zone / hlf_Wave.
//
// Output: MED patched HighLife to mix each voice straight into the MED mix
// channel of the track that played it (setMixContext, render); render's own
// output buffers stay silent unless HighLife hosts a plugin (not built).
//
// Threading: HighLife's own lock / unlock (0x40E0F0 / 0x40E100) are empty;
// MED serialised the player's noteOn / noteOff and the mixer's render under
// app().songLock. Callers do the same.
//
// Declared by core.song; the adapter: libmed/src/Core/HighLifeInstrument*.cpp
// over third_party/highlife (built by cmake/HighLifePatch.cmake with the
// pieces in libmed/src/HighLife).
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
    // True: the upstream engine is built in (it was false while libmed had
    // only a stand-in that kept the chunk and rendered silence).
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
    // size. The voices are added into the mix channels of the current
    // MixContext (0x416850); outs[0] / outs[1] are then cleared (MED left the
    // hosted plugin's output there).
    void render(float** outs, int frames);
    // The instrument's own output buffers (MED: std::vector<float> at
    // CHighLife+400 / +424, which the mixer grows to g_mixBlockFrames before
    // render and the mix channels read afterwards).
    std::vector<float>& outputBuffer(int ch);

    // MED patched its HighLife build to mix through MED's own channels: the
    // mixer stores its state into CHighLife+372..+392 before each render
    // (Mixer::mixChannels 0x481A90) and the block render (0x416850) adds
    // each voice whose tag (noteOn's, MED: the track) is a mix channel
    // straight into that channel's int32 output buffer, at master volume *
    // 32767 with the channel's pan (pan > 0.5: left * 2 * (1 - pan), else
    // right * 2 * pan), interleaved L / R when stereo, (L + R) * the mean
    // of the two gains when mono. Voices with another tag go to HighLife's
    // own mix, which MED never outputs. +392 is HighLife's tempo (LFO and
    // delay sync): MED stores Mixer+75620 there, which is 120 until a BPM
    // setTempo writes its bpmMode byte (1) into it, a MED bug kept.
    struct MixContext {
        const float* channelPan = nullptr;   // +372 Mixer+8: MixChannel::pan (+120) of each channel
        uint32_t numChannels = 0;            // +376 / +384 Mixer+8200 (stored twice)
        int32_t* const* channelOut = nullptr;  // +380 per channel MixChannel::outBuffer (+112) at the
                                             //      start of mixChannels, numChannels entries
        bool stereo = true;                  // +388 (ctor 0x40D280: 1)
        int32_t mixerUnk75620 = 120;         // +392 Mixer+75620, the tempo (ctor: 120)
    };
    void setMixContext(const MixContext& ctx);
    // CHighLife+976772 (a VSTi hosted by HighLife) && +976776 (active): Mixer::fillBuffer adds outputBuffer(0/1) * 32767 to the stereo output then.  // added by core-mixer
    bool hostedPluginActive() const;  // added by core-mixer

    // --- Additions for libmed's UI and tests (no MED counterpart) ---------
    // Upstream's per-file import (CHighLife::tool_sample_import_dlg without
    // its dialog): a zone appended to the current program, loaded through
    // hlf_Zone::loadWave (MED 0x41B330: .wav, .mp3, else raw), the program
    // named after the first file. False (and no zone) when nothing loaded.
    bool importSample(const std::string& path);
    // Zones of the current program; voices sounding (amp envelope running).
    int zoneCount() const;
    int activeVoiceCount() const;

    // --- Editor (MED's HighlifeEditWindow, ui.instr 0x44A0E0 / 0x447A10:
    // vtable +116 getEditor, editor vtable +12 open(hwnd) / +16 close, open
    // flag CHighLife+396) ----------------------------------------------------
    // HighLife's own editor (discoDSP's GUI, built unchanged) runs on libmed's
    // windows.h: its window is a pixel surface the program shows
    // (editorPixels) and feeds (editorMouse, idleEditor); its menus and
    // dialogs go through med/HighLifeGui.h's Host. parentWindow is unused.
    static constexpr int EditorPixelWidth = 776;    // K_EDITOR_WIDTH x K_EDITOR_HEIGHT
    static constexpr int EditorPixelHeight = 384;
    bool openEditor(void* parentWindow = nullptr);
    void closeEditor();
    bool isEditorOpen() const;
    // WM_TIMER (HighLife's 16 ms editor timer: the play positions drawn on
    // the sample view). Call it about every 16 ms while the editor is open.
    void idleEditor();
    // The left mouse button and moves (WM_LBUTTONDOWN / UP, WM_MOUSEMOVE), in
    // the editor's pixels. Dropped while a question waits (editorBusy).
    enum class EditorMouse { Down, Up, Move };
    void editorMouse(EditorMouse kind, int x, int y);
    // The editor's pixels (0x00RRGGBB, rows from the top, EditorPixelWidth x
    // EditorPixelHeight), drawn first if HighLife asked to be (WM_PAINT);
    // nullptr when the editor is not open. editorVersion changes whenever
    // they do.
    const uint32_t* editorPixels();
    uint64_t editorVersion() const;
    // A question (message box or file dialog) waits for the user's answer.
    static bool editorBusy();
    // Stops waiting for it (a dialog that will never answer, as a browser's
    // cancelled file picker): what asked is dropped.
    static void editorCancelQuestion();
private:
    HighLifeInstrument();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace med
