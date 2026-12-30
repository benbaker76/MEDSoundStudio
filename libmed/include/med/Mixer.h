// The Mixer (RTTI, vftable 0xB5ED1C, 75632 bytes): 64 sample voices
// (MixChannel), the tick clock, the note frequency and volume tables and
// the render (fillBuffer). Player (med/Player.h, core.player) derives from
// it and supplies the sequencer through the pure virtuals; MED never
// instantiated a bare Mixer.
//
// Rendering is pulled (docs/PLAN.md). MED's output device (AudioDevice,
// DirectSound / ASIO, its own thread) called fillBuffer through the
// AudioBuffFiller interface; here the app's SDL3 audio callback calls
// render(), which runs fillBuffer exactly as the device did (the sequencer
// ticks inside it, under AppState::songLock), converts to the device format
// and delivers the scheduler's due events. Offline renders (record song to
// disk, medcli) call fillBuffer directly, as RenderDlg::playRecord did.
//
// The device pointer (+8248) is replaced by the EventScheduler the device
// owned (AudioDevice+184): created by init() when MED would have opened its
// own device (realtime playback), absent for offline renders, so
// scheduled positions / MIDI are skipped there exactly as in MED.
//
// Messages: 0x508 play-position markers to the sample editor ->
// host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::PlayMarker,
// SampleData*, position); (0, 0) = stop.
#pragma once

#include "med/AudioBuffFiller.h"
#include "med/MixChannel.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace med {

class EventScheduler;   // med/EventScheduler.h
class Instrument;       // med/Song.h
class MixGroupList;     // med/MixGroup.h
class PlayPosition;     // med/Song.h
class Sample;           // med/Sample.h
struct MidiDump;        // med/Song.h
struct TempoSettings;   // med/Song.h (MED's TempoInfo)

constexpr int MaxMixChannels = 64;
constexpr int NoteFreqFinetunes = 16;   // finetune -8..7 (row finetune + 8)
constexpr int NoteFreqNotes = 72;

// ---------------------------------------------------------------------------
// Render globals of the mixer module (kept as globals: port first).
// Frames in the block being rendered by fillBuffer (VST instrument buffers).
extern uint32_t g_mixBlockFrames;     // 0xDC8234
// Offset of the current sub-block (tick slice) inside that block.
extern uint32_t g_mixFrameOffset;     // 0xDC8238
// Running sample position handed to VST instruments' processReplacing;
// mixChannels adds each slice, MED's AudioDevice zeroed it at start / stop.
extern int32_t g_audioPlaying;        // 0xDC823C
// Per instrument index: the VST instrument's float output L / R
// (std::map<int, std::vector<float>>, lookup 0x481950, dtor 0x4815E0).
extern std::map<int, std::vector<float>> g_mixerBufMapA;   // 0xDC8240
extern std::map<int, std::vector<float>> g_mixerBufMapB;   // 0xDC8260

// ---------------------------------------------------------------------------
class Mixer : public AudioBuffFiller {
public:
    // 0x4804B0: 64 MixChannels, ticksPerLine 120, posNotifyChannel -1, the
    // note frequency table: row f (finetune f - 8) starts at
    // (f - 8) * 7.778532836 + 1046.502261 Hz, each note * 1.059463094
    // (x87 double, truncated to uint16 per entry).
    Mixer();
    // 0x480600 (vtable +0; scalar deleting dtor 0x4806A0): deletes the
    // device (here the scheduler), destroys the channels.
    ~Mixer() override;
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    // ---- virtuals (vftable 0xB5ED1C) ----
    // vtable +4, 0x4825B0: the render. timeMs = output time of out[0];
    // out = interleaved int32 (stereo) or mono, bytes = its size. Under
    // AppState::songLock: loop { mixChannels up to the next tick; groups->
    // applyFilters; at a tick boundary framesMixed = done so far, doTick(),
    // framesUntilNextTick += framesPerTick (+1 on 16.16 carry) }; VST
    // instrument outputs; groups->mixDown(out); totalFramesMixed += frames.
    // Also posts the position marker (0x508) of the watched channel.
    // out == null: postSongEnd() (vtable +16).
    void fillBuffer(uint32_t timeMs, int32_t* out, unsigned bytes) override;
    // vtable +8, 0x47FC30: sets VoiceStopped; if ch is the watched channel,
    // the stop marker (0x508 with 0, 0) and the watch is cleared.
    // Player overrides it (0x488610, "stopTrack").
    virtual void stopChannel(unsigned ch);
    // vtable +12 (pure): one sequencer tick. Player::doTick 0x48AED0.
    virtual void doTick() = 0;
    // vtable +16 (pure): fillBuffer called without an output buffer.
    // Player::postSongEnd 0x488850.
    virtual void postSongEnd() = 0;
    // vtable +20 (pure): two int arguments, no caller found; Player's is
    // empty (0x488840, `ret 8`).
    virtual void vfunc20(int a, int b) = 0;

    // ---- libmed render entry (replaces AudioDevice::fillBuffer 0x431DE0,
    // asioRender 0x432570 and the device thread) ----
    // Renders frames output frames: fillBuffer(outputTimeMs(), mixBuf, bytes)
    // into renderBuf, converts (mix32ToInt16 with clipping / mix32ToFloat),
    // advances renderedFrames, then scheduler->process(audible time) when
    // realtime. int16: channels as the mixer (stereo flag); float: always
    // interleaved stereo (mono duplicated, as for ASIO). Requests larger
    // than init's bufFrames are rendered in bufFrames pieces (each a
    // fillBuffer call, as MED's device filled its ring in frame-sized
    // pieces). Not running: writes silence. Called from the app's audio
    // thread only; holds AppState::songLock throughout, so init / shutdown
    // from another thread must hold it too.
    void render(int16_t* out, unsigned frames);
    void render(float* out, unsigned frames);
    // Output time of the next rendered frame, in ms since init().
    uint32_t outputTimeMs() const;
    // The output latency the app measured (SDL stream queue + device):
    // scheduled events are delivered that much after they were rendered.
    void setOutputLatencyMs(uint32_t ms) { outputLatencyMs = ms; }
    EventScheduler* getScheduler() const { return scheduler.get(); }

    // ---- channels ----
    // 0x47EF40: sets VoiceStream on channel ch; returns its flags'
    // address in MED (used only as non-null): here the channel.
    MixChannel* beginStream(unsigned ch);
    // 0x47EF60: releaseData / releaseLength = buf / len; if VoiceStream was
    // set: data[0] = buf (null when len 0), loop [0, len), position 0;
    // flags = VoiceLoop in every case. Synth waveforms (core.synth).
    MixChannel* setStreamBuffer(unsigned ch, int16_t* buf, int len);
    // 0x47EFB0: fetchFn (interpolating if cfg 1500), pan = (pan + 16) / 32,
    // volumes from vol (0..), pan (-16..16), masterVolCached and
    // effChannels: stereo out volL = master * vol * (16 - pan) /
    // (406400 * effChannels), volR with (pan + 16); mono out volL = master *
    // vol / (12700 * effChannels). mixFn by source / output channels, or
    // advance when vol == 0 or there is no data.
    void setChannelVolume(unsigned ch, uint16_t vol, int16_t pan);
    // 0x47F460: playing channel: integer position += delta if in [0, loopEnd).
    void seekChannelRelative(int ch, int delta);
    // 0x47F490: playing channel: position = pos.0 if pos in [0, loopEnd).
    void setChannelPosition(int ch, int pos);
    // 0x47F670: watch channel ch for the sample editor's play marker
    // (MED: hwnd = Song+10376; cookie = sample->data, the marker's wParam).
    // notify false (MED: hwnd null) clears the target but keeps ch.
    void setPositionNotify(int ch, bool notify, const Sample* sample);
    // 0x47F6B0: sends the stop marker (0, 0) if a target is set, clears it;
    // posNotifyChannel = -1.
    void clearPositionNotify();
    // 0x47FC90: plays s on ch. flags: 1 backwards, 2 loop (only when
    // loopLen > 4), 4 ping-pong. Clamps the loop to the sample, sets range
    // and position (backwards from the end), data pointers (stereo: data[1]
    // = right, VoiceStereo), VoiceStopped when the sample is empty.
    // `unused` was never read.
    void playSample(unsigned ch, const Sample& s, int unused, unsigned startOffs,
                    unsigned loopStart, unsigned loopLen, uint8_t flags);
    // 0x47FDD0: plays [start, start + len) of s, forward, looping if loop.
    void playSampleRange(unsigned ch, const Sample& s, int unused, unsigned start,
                         unsigned len, bool loop);
    // 0x480450: step = (freq << 32) / mixRate (unsigned 64-bit divide);
    // freq outside 1..65535, or a zero step, stops the channel.
    void setChannelFrequency(unsigned ch, int freqHz);

    // ---- tables / conversions ----
    // 0x47F2D0: when running and (masterVol, numChannels, stereo, volMode)
    // changed: caches them, effChannels = numChannels (halved when stereo
    // and not volMode, if > 1), fills volumeTable[v][s] = clamp(s * 256 *
    // master * (v + 1) / (12700 * effChannels)) (signed 32-bit, truncating).
    void buildVolumeTable(int masterVol, bool volMode);
    // 0x47F4C0: nearest note (1..72) of freq in the finetune-0 row; with
    // finetuneOut, the best finetune (-8..7) over all rows. 0 for freq 0.
    // Static: MED read this->noteFreq, which every Mixer builds identically
    // (the S3M / IT loaders call it without a player).
    static uint8_t freqToNote(unsigned freq, int* finetuneOut);
    // The note frequency table as the constructor builds it.
    using NoteFreqTable = std::array<std::array<uint16_t, NoteFreqNotes>, NoteFreqFinetunes>;
    static void buildNoteFreqTable(NoteFreqTable& t);
    // 0x4800F0: 0x81 the instrument's default rate (Instrument::playFreq
    // 0x4345B0, 22050 when 0), 0x82 / 0x83 / 0x84 = 11025 / 22050 / 44100,
    // 1..0x7F = noteFreq[ins.fineTune (+8 row offset as MED indexed)][note - 1]
    // (note > 72: the row's last entry), else 0.
    int getNoteFrequency(uint8_t note, const Instrument* ins) const;
    // 0x47FBA0: framesPerTick (+8240) and its 16.16 fraction (+8244).
    // BPM mode: v = 10 * (((mixRate << 16) + tickFracInit) / (tempo *
    // linesPerBeat)) (unsigned 32-bit, wraps as MED), int = v >> 16,
    // frac = v & 0xFFFF, unk75620 = bpmMode. Else (Amiga CIA tempo):
    // framesPerTick = mixRate * (474326 / tempo) / 716933, frac 0.
    void setTempo(const TempoSettings& t);

    // ---- lifetime ----
    // 0x47FEA0: (MED: creates the 192-byte AudioDevice when useOwnDevice.)
    // useOwnDevice true = realtime playback: creates and starts the
    // scheduler; false = offline render (
    // record to disk, Player::play offline): no scheduler. Resets the channels, stereo,
    // numChannels, tick counters, mixRate; interpolate = cfg 1500,
    // cfg1510; running; buildVolumeTable; setTempo; then
    // groups->prepare(stereo, mixRate, bufFrames) (MED: through
    // AudioDevice::open when it had a device). groups is the sub-song's
    // MixGroupList (SubSong+5524).
    void init(int mixRate, int numChannels, bool stereo, int masterVol, bool volMode,
              unsigned bufFrames, const TempoSettings& tempo, bool useOwnDevice,
              MixGroupList* groups);
    // 0x4800B0: stops and deletes the scheduler (MED: the device), not running.
    void shutdown();
    // 0x488150 (AudioBuffer* in symbols): the playing sub-song's mix groups.
    void setOutputBuffer(MixGroupList* g) { groups = g; }
    // 0x488160: cfg 1506; MED passed it to the device constructor. Kept
    // for the app's device choice.
    void setOutputDevice(int dev) { outputDeviceSel = dev; }
    // 0x4881B0
    bool isRunning() const { return running; }

    // ---- scheduled events (audio.backend 0x47F160..0x47F1E0, midi
    // 0x47F200..0x47F280): stamped bufferTimeBaseMs + 1000 *
    // framesMixed / mixRate; no-ops without a scheduler ----
    // 0x47F160
    void schedulePositionUpdate(const PlayPosition& pos);
    // 0x47F1A0
    void scheduleSyncMarker();
    // 0x47F1E0: pending position events -> done (EventScheduler::cancelPositions).
    void cancelScheduledPositions();
    // 0x47F200 (implemented by midi)
    void scheduleMidi(int port, uint32_t shortMsg);
    // 0x47F240: port -1 (MIDI clock F8 / FA / FC). (midi)
    void scheduleMidiAllPorts(uint32_t shortMsg);
    // 0x47F280: port >= 0 only. (midi)
    void scheduleMidiSysex(int port, const MidiDump* dump);

    // ---- render internals ----
    // 0x481A90: one slice of frames: HighLife instruments (type 3: rate,
    // block size, the channel table and output pointers, processInternal
    // replacing), VST instruments (type 4: suspend / set rate / block
    // size / resume as needed, processReplacing into g_mixerBufMapA/B at
    // g_mixFrameOffset), then every playing channel's mixFn, and every
    // channel's outBuffer advances by frames (* 2 when stereo).
    // g_audioPlaying += frames.
    void mixChannels(int frames, bool stereo);

    //                                                      +0  vftable
    //                                                      +4  padding (MixChannel is 8-aligned)
    std::array<MixChannel, MaxMixChannels> channels;     // +8 (128 bytes each)
    uint32_t numChannels = 0;                            // +8200
    uint32_t effChannels = 0;                            // +8204 for the volume formulas

    // Port addition (the UI's VU meters): each channel's level in the last
    // render, 0..1 at full volume: the peak of the sample data it played,
    // times its volume (scaled back from effChannels). The audio thread
    // raises it, the UI takes it (exchange 0). HighLife / VST instruments
    // mix their own voices and leave theirs at 0.
    std::array<std::atomic<float>, 64> channelPeak{};
    // ... and each channel's recent signal for the oscilloscopes: a ring of
    // ScopePoints values (-1..1, one per ScopeStep output frames), written
    // here, read by the UI from scopeWrite[c] back.
    static constexpr int ScopePoints = 256;
    static constexpr int ScopeStep = 16;
    std::array<std::array<std::atomic<float>, ScopePoints>, 64> scope{};
    std::array<std::atomic<uint32_t>, 64> scopeWrite{};
    void measurePeak(uint32_t c, int32_t p0, int frames);
    void scopeSilence(uint32_t c, int frames);
    uint32_t mixRate = 0;                                // +8208
    int32_t outputDeviceSel = 0;                         // +8212 cfg 1506
    uint16_t tickFracInit = 0;                           // +8216
    uint64_t totalFramesMixed = 0;                       // +8224
    uint32_t framesUntilNextTick = 0;                    // +8232
    uint32_t tickFracAccum = 0;                          // +8236 16.16 (carry out of the low word)
    uint32_t framesPerTick = 0;                          // +8240
    uint32_t framesPerTickFrac = 0;                      // +8244 16-bit fraction
    std::unique_ptr<EventScheduler> scheduler;           // +8248 was AudioDevice* (its +184)
    // [finetune + 8][note - 1], Hz.
    NoteFreqTable noteFreq{};                            // +8252
    // [volume - 1][sample high byte as uint8]: 127 x 256 (0..127 positive,
    // 128..255 negative). The mix loops of this module use the float
    // volumes instead; no reader found yet.
    std::array<std::array<int16_t, 256>, 127> volumeTable{};  // +10556
    int32_t masterVolCached = 0;                         // +75580
    bool volModeCached = false;                          // +75584
    int32_t numChannelsCached = 0;                       // +75588
    bool stereoCached = false;                           // +75592
    uint32_t framesMixed = 0;                            // +75596 frames of this buffer before the current tick
    bool posNotify = false;                              // +75600 MED: HWND to post 0x508 to
    const void* posNotifyCookie = nullptr;               // +75604 SampleData* of the watched sample (marker wParam)
    bool cfg1510 = false;                                // +75608 cfg 1510 (meaning unknown, not read here)
    bool interpolate = false;                            // +75609 cfg 1500
    MixGroupList* groups = nullptr;                      // +75612 the playing sub-song's mix groups
    uint32_t bufferTimeBaseMs = 0;                       // +75616 timeMs of the block being rendered
    int32_t unk75620 = 120;                              // +75620 120 at construction, bpmMode after a BPM setTempo; handed to HighLife
    int32_t posNotifyChannel = -1;                       // +75624
    bool stereo = false;                                 // +75628
    bool running = false;                                // +75629
    bool stopRequested = false;                          // +75630 set by the Player; ends the render loop

    // libmed render state (no MED offset).
    uint32_t bufFrames = 0;            // init's bufFrames: the groups' buffers hold this many frames
    std::vector<int32_t> renderBuf;
    uint64_t renderedFrames = 0;
    uint32_t outputLatencyMs = 0;
    // the port's (stem export): only this channel is heard, -1 for all. The
    // others play on, so that whatever they do to the song (tempo, jumps,
    // filters, instrument volumes) still happens, but into a buffer that is
    // dropped; notes for VST instruments, which have an output of their own,
    // are not sent (Player::playNote).
    int32_t soloChannel = -1;
    std::vector<int32_t> droppedMix;
    bool isDropped(int ch) const { return soloChannel >= 0 && ch != soloChannel; }
    // the port's: the tempo's lines per beat (setTempo, BPM mode), for
    // following MIDI clock (MidiSync: a beat is 6 * linesPerBeat ticks)
    int tempoLinesPerBeat = 4;
};

} // namespace med
