// The sequencer: MED's Player (RTTI name, vftable 0xB5EFB4, 0x20AE0 bytes,
// g_app+1600), derived from the Mixer. It runs inside the render:
// Mixer::fillBuffer calls doTick() (vtable +12) once per tick between
// sub-blocks, under the song lock (AppState::songLock, g_app+1576), so
// the sequencer is tick-accurate with the audio.
//
// The UI thread starts / stops playback (play, stop), triggers notes
// (queueNote, playBlockLine: drained by the next doTick under
// noteQueueLock) and previews samples (playSamplePreview: started by the
// next doTick). MIDI output goes through the Mixer's scheduler
// (Mixer::scheduleMidi), stamped with the render time.
//
// Port-first (docs/PORTING.md): every member keeps its MED offset in its
// comment (from the start of the Player object; the Mixer base occupies
// +0..+75631). A decompiled `this[48 * t + 18909]` is
// `trackStates[t]`, `*(_DWORD *)(this + 87924)` is `playingSong`.
#pragma once

#include "med/Mixer.h"
#include "med/Sample.h"
#include "med/Song.h"
#include "med/SynthTable.h"   // g_synthVibratoWave (0xB5EEF0), also read by doTick's 0x04/0x14 vibrato

#include <array>
#include <cstdint>
#include <mutex>
#include <set>

namespace med {

// ---------------------------------------------------------------------------
// Per-track playback state, 192 bytes, Player+75636 + 192 * track.
// The synth-sound sequencer (Player::runSynthSequences, core.synth) keeps
// its state in +96..+180.
struct TrackState {
    uint8_t lastNote = 0;          // +0   last note triggered on the track (1-based, MED note); arpeggio base
    int32_t instr = 0;             // +4   instrument index (0-based) of the last instrument number seen
    uint8_t volume = 0;            // +8   0..127 (from Instrument::volume; 0x0C / 0x05.. / 0x1A / 0x1B change it)
    int8_t midiChannel = 0;        // +9   0..15 (Instrument::midiChannel - 1)
    // +10: MIDI note being held + 1 (1..0x80); 0 none; 0xFF = held but
    // send no note-off (Instrument flag 0x10) / reset by stop().
    uint8_t midiHeldNote = 0;
    // +11: 0x01 play backwards (cmd 0x20 with arg 0); 0x02 synth waveform
    // position set by cmd 0x0E (keep it at the next note); 0x04 note off
    // (note 0x80 in the block: release on the next tick).
    uint8_t flags = 0;
    int32_t midiPort = 0;          // +12  MIDI out port (Instrument::outputPort); VST instrument: Instrument::index | 0x80
    // +16: hold countdown in ticks; -1 = held for ever. Reset from `hold`
    // at each note; a line with only an instrument number extends it by
    // ticksPerLine.
    int32_t holdCounter = 0;
    int32_t hold = 0;              // +20  Instrument::hold (cmd 0x08 low nibble; MIDI: whole arg)
    int32_t decay = 0;             // +24  Instrument::decay (cmd 0x08 high nibble)
    int32_t decayLeft = 0;         // +28  copy of decay at note start (synth: vol-table release position)
    int32_t fadeSpeed = 0;         // +32  volume decrement per tick after release (2 * decay)
    int32_t transpose = 0;         // +36  Instrument::transpose
    int32_t fineTune = 0;          // +40  Instrument::fineTune, -8..7 (cmd 0x15)
    int32_t arpeggioAdjust = 0;    // +44  frequency offset of cmd 0x00 this tick (cleared by updateTrackOutput)
    int32_t vibratoAdjust = 0;     // +48  frequency offset of vibrato / cmd 0x13 this tick (cleared by updateTrackOutput)
    int32_t sampleOffset = 0;      // +52  start offset of the next note (cmd 0x19: arg << 8)
    uint8_t note = 0;              // +56  note of the current line to trigger (1-based; 0 none)
    // +60: 0 normal; 1 skip this track's commands; 2 do not trigger the
    // note (track muted, portamento 0x03, retrigger 0x1F / 0x0F F2..F5).
    int32_t triggerMode = 0;
    int32_t frequency = 0;         // +64  current playing frequency, Hz
    int32_t portaTarget = 0;       // +68  portamento (0x03 / 0x05) target frequency; 0 none
    uint16_t portaSpeed = 0;       // +72  portamento speed (period units)
    int32_t filterSweepTarget = 0; // +76  cmd 0x23: target cutoff value ((arg1 + 1) << 8); 0 none
    uint16_t filterSweepSpeed = 0; // +80  cmd 0x23: 20 * arg2 per tick
    int32_t filterSweepValue = 0;  // +84  current cutoff value (Filter::freqToValue units, 0..0x10000)
    uint8_t vibratoShift = 0;      // +88  5 (cmd 0x04) or 6 (cmd 0x14)
    uint8_t vibratoSpeed = 0;      // +89
    uint8_t vibratoDepth = 0;      // +90
    uint8_t synthVolume = 0;       // +91  synth volume + 1 for this tick (0 = use `volume`); set by runSynthSequences
    uint16_t vibratoPhase = 0;     // +92
    bool isMidi = false;           // +94  instrument is a MIDI instrument: commands go to doMidiCommand first
    // ---- synth sound sequencer (runSynthSequences 0x48A590) ----
    // +96: 0 not a synth sound; 1 synth (waveforms streamed with
    // Mixer::setStreamBuffer); 2 hybrid (wave 0 is the sample).
    int32_t synthMode = 0;
    int32_t synthPitchOffset = 0;  // +100 wf table F2/F3 slide accumulator (F6 resets)
    int32_t synthVibPhase = 0;     // +104
    int32_t synthVibSpeed = 0;     // +108 wf F5
    int32_t synthVibDepth = 0;     // +112 wf F4
    int32_t synthVibWave = 0;      // +116 wf F7: 0 built-in sine, n = waveform n - 1
    int32_t synthArpStart = 0;     // +120 wf FC: start of the arpeggio run in the wf table
    int32_t synthArpPos = 0;       // +124 current arpeggio position, 0 = none
    int32_t volTablePos = 0;       // +128
    int32_t wfTablePos = 0;        // +132 (cmd 0x0E sets it)
    int32_t volWait = 0;           // +136 vol F1
    int32_t wfWait = 0;            // +140 wf F1
    int32_t volSlide = 0;          // +144 vol F2 (-) / F3 (+)
    int32_t pitchSlide = 0;        // +148 wf F2 (+) / F3 (-)
    int32_t volSpeed = 0;          // +152 vol F0 (SynthSound::volSpeed at note start)
    int32_t wfSpeed = 0;           // +156 wf F0 (SynthSound::wfSpeed at note start)
    int32_t volCounter = 0;        // +160 ticks left until the next vol-table step
    int32_t wfCounter = 0;         // +164 ticks left until the next wf-table step
    int32_t envelopeWave = 0;      // +168 vol F4/F5: envelope waveform + 1; 0 none
    bool envelopeLoop = false;     // +172 F5 loops, F4 runs once
    uint16_t envelopePos = 0;      // +174 0..127
    int32_t synthVol = 0;          // +176 synth volume 0..64
    uint8_t synthArpBase = 0;      // +180 note the arpeggio is relative to
    // ---- VST instrument note held on this track ----
    int32_t vstHeldNote = 0;       // +184 MIDI note number
    int32_t vstHeldInstr = 0;      // +188 instrument index + 1; 0 none
};

// A note trigger queued by the UI (queueNote), 12 bytes at Player+88048.
struct NoteQueueEntry {
    uint8_t note = 0;              // +0  0 = free slot; 1..0x80 note + 1, 0x81..0x84 special notes
    int32_t instr = 0;             // +4  0-based
    int32_t track = 0;             // +8
};

// ---------------------------------------------------------------------------
class Player : public Mixer {
public:
    static constexpr int NoteQueueSize = 8;
    static constexpr int MaxPendingMidi = 64;
    static constexpr int MidiChannels = 16;
    static constexpr int MidiPorts = 256;   // port | 0x80 = VST-out port

    // Per [MIDI channel][port] caches, so MED only sends a bank / program /
    // NRPN-RPN select / pitch bend when it changes. A decompiled
    // `this[256 * ch + 26149 + port]` is `midiPitchBend[ch][port]`.
    template <typename T>
    using MidiCache = std::array<std::array<T, MidiPorts>, MidiChannels>;

    // 0x48A240. MED's ctor tail at 0x48A32D is an IDA mis-split (not a function).
    Player();
    // 0x48A350 (scalar deleting dtor 0x48A460). vtable +0.
    ~Player() override;

    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    // ---- virtuals (Player vftable 0xB5EFB4) ----
    // vtable +4 is Mixer::fillBuffer (0x4825B0), not overridden.
    // vtable +8: silences a track (MIDI / VST / HighLife note-off, or stops
    // the mixer channel). symbols.json calls it Player::stopTrack; it
    // overrides Mixer::stopChannel (0x47FC30) in the same slot.
    void stopChannel(unsigned track) override;                     // 0x488610
    void stopTrack(unsigned track) { stopChannel(track); }
    // vtable +12: one sequencer tick (called by Mixer::fillBuffer).
    void doTick() override;                                       // 0x48AED0
    // vtable +16: the render reached the end of the song (stop requested
    // by a STOP playseq entry or 0x0F FE): clears `playing`, posts
    // WM_COMMAND 40029 (stop) to the main window.
    void postSongEnd() override;                                  // 0x488850
    // vtable +20: empty in Player (`ret 8`), pure in Mixer; caller unknown.
    void vfunc20(int /*a*/, int /*b*/) override {}                // 0x488840

    // ---- transport ----
    // Starts playback of `song`'s current sub-song. blockMode: play the
    // current block (playPos.blockOnly); fromCursor: from the edit line
    // (block mode) / from the section start (song mode) rather than the
    // start; startPlaying false: only start the mixer (note / sample
    // preview, sequencer idle); offline: no output device and no player
    // lock (record to disk renders by calling fillBuffer itself). Song null
    // stops. Already running with startPlaying and not offline: only
    // switches mode. Throws OM_Error_Misc (string 289) when another player
    // holds the player lock. Notifies MainMsg::PlayState.
    void play(Song* song, bool fromCursor, bool blockMode, bool startPlaying, bool offline);  // 0x489520
    // The port's: plays the song on from exactly the sub-song's position
    // (play() puts it at the song or section start), for MIDI continue.
    void playFromPosition(Song* song)
    {
        keepPositionOnce = true;
        play(song, false, false, true, false);
        keepPositionOnce = false;
    }
    bool keepPositionOnce = false;
    void stop();                                                  // 0x488260
    // Copies the sub-song's position into playPos (user moved the cursor while playing).
    void syncPlayPosition();                                      // 0x488500
    // Rebuilds the mixer volume table from the sub-song master volume.
    void updateMasterVolume();                                    // 0x489BD0

    // ---- UI triggers ----
    void queueNote(Song* song, uint8_t note, int track, int instr);  // 0x489A50
    // Queues every note of a block line (keyboard / step playing).
    void playBlockLine(Song* song, unsigned block, int line);     // 0x48C930
    // Plays [start, start + len) of `s` on channel `ch` at `freq` Hz from the next tick.
    void playSamplePreview(Song* song, int ch, const Sample& s, int freq,
                           unsigned start, unsigned len, bool loop);  // 0x489B20
    void setTrackEnabled(int track, bool on);                     // 0x4881C0
    // 0x46F6A0 (symbols.json: Player::isKeyDown, a misread accessor of trackEnabled).
    bool isTrackEnabled(int track) const { return trackEnabled[size_t(track)] != 0; }

    // ---- sequencer internals ----
    void playNote(int track, uint8_t note, unsigned instr);       // 0x489C10
    void playMidiNote(int track, uint8_t note, const Instrument& ins);  // 0x489300
    // A track command of a MIDI-instrument track; false = not a MIDI
    // command, run it as a normal command.
    bool doMidiCommand(TrackState& ts, const CmdCell& cmd);       // 0x488880
    void resetMidiState();                                        // 0x489210
    void flushPendingMidiNotes();                                 // 0x488210
    // Frequency and volume of one track to its mixer channel (runs the
    // synth sequencer for synth tracks).
    void updateTrackOutput(const SubSong& ss, unsigned track);    // 0x48AD90
    // The synth-sound sequencer (volume and waveform tables); returns the
    // frequency. Implemented in core.synth (src/Core/SynthPlayer.cpp).
    // `wf` is the instrument's sample (hybrid wave 0), null if none.
    int runSynthSequences(unsigned track, TrackState& ts, const SynthSound* synth, const Sample* wf);  // 0x48A590
    // doTick's second command switch (every tick, the line being played)
    // and the 0x23 filter sweep, for one track; part of 0x48AED0.
    void runTickCommand(SubSong& ss, int track, TrackState& ts, const CmdCell& cell);
    // PlayPosition filter: a STOP playseq entry (type 1) sets stopAtPlaySeqStop.
    static bool onStopPlayCallback(PlaySeqEntry* e);              // 0x4881E0

    // ---- state ----
    // +75632: which synth-sequence error was already posted (0 none, 2
    // table / waveform error strings 279/280, 3 hybrid string 281).
    int32_t synthErrorShown = 0;
    std::array<TrackState, MaxTracks> trackStates{};  // +75636 (64 * 192)
    Song* playingSong = nullptr;                      // +87924 song being played (not owned)
    int32_t tick = 0;                                 // +87928 tick in the line (commands mostly act at tick 0)
    int32_t lineDelay = 0;                            // +87932 lines left to wait (0x1E pattern delay, 0x0F F7)
    int32_t numTracks = 0;                            // +87936 SubSong::numTracks at play()
    int32_t cmdLine = 0;                              // +87940 line whose commands run on the following ticks
    int32_t jumpTarget = 0;                           // +87944 argument of the pending jump
    int32_t cmdBlock = 0;                             // +87948 block of cmdLine
    // +87952 pending jump at the end of the line: 0 none; 1 next playseq
    // position at line jumpTarget (0x1D, 0x0F 00; PlayPosition 0x43FFF0);
    // 2 line jumpTarget of this block (0x16 loop); 3 playseq position
    // jumpTarget (0x0B).
    int32_t jumpMode = 0;
    int32_t loopStartLine = 0;                        // +87956 0x16 00
    int32_t loopCount = 0;                            // +87960 0x16 xx
    bool playing = false;                             // +87964 sequencer running (song or block)
    // +87968: the position being played (56 bytes; its blockOnly at +88016
    // is MED's "play mode", 1 = block). The sub-song's own position
    // follows the audible one through Mixer::schedulePositionUpdate.
    PlayPosition playPos;
    std::recursive_mutex noteQueueLock;               // +88024 CRITICAL_SECTION
    std::array<NoteQueueEntry, NoteQueueSize> noteQueue{};  // +88048
    int32_t noteQueueCount = 0;                       // +88144
    std::array<uint8_t, MaxTracks> trackEnabled{};    // +88148 0 = muted (set to 1 by the ctor)
    MidiCache<uint16_t> midiBankCache{};              // +88212 last bank sent (Instrument::midiBank), 0 = none
    MidiCache<uint16_t> midiProgramCache{};           // +96404 last program sent (1-based), 0 = none
    MidiCache<int32_t> midiPitchBend{};               // +104596 14-bit bend << 5, centre 0x40000
    MidiCache<uint8_t> midiLastCC{};                  // +120980 controller number of the last 0x00 / 0x05 command
    MidiCache<uint16_t> midiParamCache{};             // +125076 last NRPN/RPN selected (RPN | 0x4000), 0xFFFF none
    // Note-ons of the current tick, sent after all commands (so controller
    // and program changes go first).
    std::array<uint32_t, MaxPendingMidi> pendingMidiMsgs{};  // +133268 short messages
    std::array<int32_t, MaxPendingMidi> pendingMidiPorts{};  // +133524
    int32_t pendingMidiCount = 0;                     // +133780
    // Sample preview request, started by the next doTick.
    int32_t previewChannel = 0;                       // +133784
    Sample previewSample;                             // +133788 (12 bytes)
    int32_t previewFreq = 0;                          // +133800 Hz
    uint32_t previewStart = 0;                        // +133804 frames
    uint32_t previewLen = 0;                          // +133808 frames
    bool previewLoop = false;                         // +133812
    bool previewPending = false;                      // +133816
    bool stopAtPlaySeqStop = false;                   // +133817 a STOP entry / 0x0F FE was reached
    // The port's: end the song where it would start to repeat (stem
    // export), instead of looping for ever. A repeat is entering a playing
    // sequence position at a line it was entered at before; 0x16 loops
    // inside a block are not. Set before play(), which forgets the
    // positions; the last line plays out, then stopRequested is set.
    bool stopAtRepeat = false;
    bool repeatReached = false;
    std::set<std::array<int32_t, 3>> enteredPositions;   // section, playseq position, line
    void noteEnteredPosition();
    // +133820: MED's named mutex "OctaMED_Player_Mutex" (one MED playing
    // at a time, system-wide), taken by play() and released by stop().
    // Here a process-wide flag in Player.cpp (play() and stop() may run on
    // different threads, which a std::mutex does not allow); the
    // cross-process part is dropped. mutexHeld: this player holds it.
    bool mutexHeld = false;                           // +133824
    int32_t suspendNesting = 0;                       // +133828 PlayerSuspender depth
    bool sendMidiClock = false;                       // +133832 MIDI clock F8 every tick (FA at start)
    bool sendMidiStartStop = false;                   // +133833 FA / FC
    bool midiStartPending = false;                    // +133834 FA still to send
    int32_t mixRateHz = 0;                            // +133836 cfg 1504 (11025 / 22050 / 44100 / 48000)
    int32_t bufferSize = 0;                           // +133840 cfg 1501
    // +133844..+133855: never seen accessed (object is 0x20AE0 bytes).
};

} // namespace med
