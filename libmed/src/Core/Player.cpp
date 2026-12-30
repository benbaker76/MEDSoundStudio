// Player (core.player): transport, note triggering, MIDI output and the
// per-track output stage. The tick itself (doTick 0x48AED0) is in
// Player_Tick.cpp, the synth sequencer (runSynthSequences) in
// SynthPlayer.cpp (core.synth).
//
// MED's player reached the song through Player+87924 and everything else
// through g_app; here med::app() (AppState.h). Window messages go to the
// host (Host.h): SendMessage(main, 0x8110) -> MainMsg::PlayState,
// PostMessage(WM_COMMAND 40029) -> Host::postCommand. The play-time timer
// MED started / stopped (OctaMEDWin::startPlayTimer / stopPlayTimer) is the
// program's, driven by the PlayState notification.
#include "med/Player.h"

#include "med/AppState.h"
#include "med/Config.h"
#include "med/Errors.h"
#include "med/EventScheduler.h"
#include "med/FXPlugin.h"
#include "med/HighLife.h"
#include "med/Host.h"
#include "med/MidiOut.h"
#include "med/MixGroup.h"
#include "Vst/aeffect.h"

#include <atomic>

namespace med {

namespace {

// "OctaMED_Player_Mutex" (Player+133820), process-wide here: taken by
// play() (unless offline), released by stop().
std::atomic<bool> g_playerMutexTaken{false};

// A VstMidiEvent as MED built it on the stack: type 1, 32 bytes, three
// data bytes, everything else zero; handed to FXPlugin vtable +48.
void sendVstMidi(FXPlugin* plugin, uint8_t status, uint8_t data1, uint8_t data2)
{
    VstMidiEvent ev{};
    ev.type = kVstMidiType;
    ev.byteSize = 32;
    ev.midiData[0] = char(status);
    ev.midiData[1] = char(data1);
    ev.midiData[2] = char(data2);
    plugin->sendMidiEvent(&ev);
}

// MED ORed the track's MIDI channel into short messages as a signed char
// (`*(char *)(ts + 9)`): a channel of -1 (instrument channel 0) sets every bit.
inline uint32_t chanBits(const TrackState& ts)
{
    return uint32_t(int32_t(ts.midiChannel));
}

// [channel][port] of the MIDI caches. MED indexed with the signed channel
// byte and the port dword unchecked; masked here to stay inside the arrays.
inline size_t cacheCh(int ch) { return size_t(ch) & (Player::MidiChannels - 1); }
inline size_t cachePort(int port) { return size_t(port) & (Player::MidiPorts - 1); }

// cfg 1504 index -> Hz; other values leave `rate` unchanged (MED's switch).
void mixRateFromConfig(int32_t& rate)
{
    switch (Config::getValue(1504)) {
    case 0: rate = 11025; break;
    case 1: rate = 22050; break;
    case 2: rate = 44100; break;
    case 3: rate = 48000; break;
    default: break;
    }
}

} // namespace

// 0x48A240
Player::Player()
{
    // Mixer(), playPos (0x434960), noteQueueLock, the empty note queue and
    // the preview Sample (0x463270) are the members' constructors; the
    // track states are value-initialised (MED: memset 12288).
    mutexHeld = false;
    trackEnabled.fill(1);
    playingSong = nullptr;
    noteQueueCount = 0;
    pendingMidiCount = 0;
    previewPending = false;
    suspendNesting = 0;
    sendMidiClock = false;
    sendMidiStartStop = false;
    resetMidiState();
}

// 0x48A350
// MED then waited for its named mutex (WaitForSingleObject with an
// uninitialised timeout); stop() has released it already.
Player::~Player()
{
    stop();
}

// 0x4881C0
void Player::setTrackEnabled(int track, bool on)
{
    trackEnabled[size_t(track)] = on;
    if (!on)
        stopChannel(unsigned(track));
}

// 0x4881E0
// The PlayPosition filter: a STOP playseq entry ends the song after the
// current line (doTick sees stopAtPlaySeqStop at the next line).
bool Player::onStopPlayCallback(PlaySeqEntry* e)
{
    if (e->type != 1)
        return false;
    if (app().player)
        app().player->stopAtPlaySeqStop = true;
    return true;
}

// 0x488210
void Player::flushPendingMidiNotes()
{
    for (int i = 0; i < pendingMidiCount; ++i)
        scheduleMidi(pendingMidiPorts[size_t(i)], pendingMidiMsgs[size_t(i)]);
    pendingMidiCount = 0;
}

// 0x488260
void Player::stop()
{
    shutdown();
    playing = false;
    synthErrorShown = 0;
    AppState& a = app();
    if (sendMidiStartStop && a.midiOut)
        a.midiOut->sendToAll(0xFC);

    // Silence the plugin instruments of the song.
    for (unsigned i = 0; i < unsigned(MaxInstruments); ++i) {
        Instrument* ins = playingSong ? &playingSong->instruments[i] : nullptr;
        if (!ins)
            continue;
        if (ins->type == InstrumentType::HighLife && ins->highLife) {
            ins->highLife->allNotesOff();
        } else if (ins->type == InstrumentType::Vst && ins->vstPlugin) {
            // Sustain (CC 64) and soft pedal (CC 67) off on channels 0..14
            // (MED's loop stops at 15).
            for (int ch = 0; ch < 15; ++ch) {
                sendVstMidi(ins->vstPlugin, uint8_t(ch | 0xB0), 64, 0);
                sendVstMidi(ins->vstPlugin, uint8_t(ch | 0xB0), 67, 0);
            }
            // "All notes off": MED wrote 123 over the status byte (the word
            // store hit midiData[0..1]), so the event is {0x7B, 0, 0}. Kept.
            sendVstMidi(ins->vstPlugin, 123, 0, 0);
        }
    }

    // cfg 2704: MIDI all-notes-off by CC 123 on every port instead of one
    // note-off per held note.
    if (Config::getValue(2704)) {
        for (TrackState& ts : trackStates)
            ts.midiHeldNote = 0xFF;
        if (a.midiOut)
            a.midiOut->allNotesOffAll();
    } else {
        for (unsigned t = 0; t < unsigned(MaxTracks); ++t)
            stopChannel(t);
    }

    if (playingSong && playingSong->curSubSong && playingSong->curSubSong->mixGroups)
        playingSong->curSubSong->mixGroups->releaseBuffers();
    playingSong = nullptr;
    if (mutexHeld) {
        g_playerMutexTaken = false;
        mutexHeld = false;
    }
    host().notify(MainMsg::PlayState, 0, 0);
    if (a.midiOut)
        a.midiOut->resetRunningStatus();
}

// 0x488500
void Player::syncPlayPosition()
{
    if (!playingSong || !playing)
        return;
    PlayPosition& src = playingSong->curSubSong->position;
    std::lock_guard<std::recursive_mutex> g(src.lock);
    cancelScheduledPositions();
    const int32_t mode = playPos.blockOnly;
    playPos = src;
    playPos.blockOnly = mode;
}

// 0x488610 (symbols: Player::stopTrack)
void Player::stopChannel(unsigned track)
{
    std::lock_guard<std::recursive_mutex> g(app().songLock);
    TrackState& ts = trackStates[track];
    const uint8_t held = ts.midiHeldNote;
    ts.synthMode = 0;
    for (unsigned i = 0; i < unsigned(MaxInstruments); ++i) {
        Instrument* ins = playingSong ? &playingSong->instruments[i] : nullptr;
        if (!ins)
            continue;
        if (ins->type == InstrumentType::HighLife && ins->highLife) {
            ins->highLife->noteOff(int(track));
        } else if (ins->type == InstrumentType::Vst && ins->vstPlugin) {
            int ch = ins->midiChannel;
            if (ch < 1)
                ch = 1;
            else if (ch > 16)
                ch = 16;
            if (uint32_t(ts.instr) == i && ts.vstHeldNote) {
                sendVstMidi(ins->vstPlugin, uint8_t((ch - 1) | 0x80), uint8_t(ts.vstHeldNote), 0);
                ts.vstHeldInstr = 0;
                ts.vstHeldNote = 0;
            }
        }
    }
    if (held) {
        ts.midiHeldNote = 0xFF;
        if (held <= 0x80) {
            const uint32_t msg = chanBits(ts) | (uint32_t(held - 1) << 8) | 0x90;
            if (running)
                scheduleMidi(ts.midiPort, msg);
            else if (app().midiOut)
                app().midiOut->sendShort(ts.midiPort, msg);
        }
    } else {
        Mixer::stopChannel(track);
    }
}

// 0x488850
// Called by Mixer::fillBuffer (vtable +16) after doTick set stopRequested.
void Player::postSongEnd()
{
    playing = false;
    host().postCommand(40029);   // ID "Stop"
}

// 0x488880
// Commands on a track whose instrument is a MIDI instrument. Most act on
// tick 0 only; the pitch bend slides (01 / 02) act on every tick. Returns
// false for a command that is not a MIDI one (0x0F other than FA / FB), so
// doTick runs it as a normal command; every other command returns true,
// handled or not.
bool Player::doMidiCommand(TrackState& ts, const CmdCell& cmd)
{
    const uint8_t c = cmd.cmd;
    const size_t ch = cacheCh(ts.midiChannel);
    const size_t port = cachePort(ts.midiPort);
    const uint32_t chb = chanBits(ts);
    switch (c) {
    case 0x00: {
        // Controller: arg1 = controller number (0 = the last one used),
        // arg2 = value.
        if (tick)
            return true;
        uint8_t cc = cmd.arg1;
        if (!(cmd.arg2 + (cc << 8)))
            return true;
        if (cc)
            midiLastCC[ch][port] = cc & 0x7F;
        else
            cc = midiLastCC[ch][port];
        scheduleMidi(ts.midiPort, chb | ((cc | (uint32_t(cmd.arg2 & 0x7F) << 8)) << 8) | 0xB0);
        return true;
    }
    case 0x01:
    case 0x02: {
        // Pitch bend slide up / down; 0000 resets to the centre.
        const uint16_t speed = uint16_t(cmd.arg2 + (cmd.arg1 << 8));
        if (speed) {
            int32_t& bend = midiPitchBend[ch][port];
            const int32_t old = bend;
            int32_t v;
            if (c == 0x01) {
                v = old + speed;
                if (v >= 0x80000)
                    v = 0x7FFFF;
            } else {
                v = old - speed;
                if (v < 0)
                    v = 0;
            }
            bend = v;
            const int32_t b14 = v >> 5;
            if (b14 != old >> 5)
                scheduleMidi(ts.midiPort, chb | ((uint32_t(b14 & 0x7F) | (uint32_t((b14 >> 7) & 0x7F) << 8)) << 8) | 0xE0);
            return true;
        }
        if (tick)
            return true;
        midiPitchBend[ch][port] = 0x40000;
        scheduleMidi(ts.midiPort, chb | 0x4000E0);
        return true;
    }
    case 0x03:
    case 0x13: {
        // Set pitch bend: centre + 8 * arg.
        if (tick)
            return true;
        const int32_t v = 8 * int32_t(uint16_t(cmd.arg2 + (cmd.arg1 << 8))) + 0x40000;
        midiPitchBend[ch][port] = v;
        scheduleMidi(ts.midiPort, chb | ((uint32_t((v >> 5) & 0x7F) | (uint32_t((v >> 12) & 0x7F) << 8)) << 8) | 0xE0);
        return true;
    }
    case 0x04:
        // Modulation wheel (CC 1).
        if (tick)
            return true;
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1) << 16) | 0x1B0);
        return true;
    case 0x05:
        // Set the controller number for 0x00 with number 0.
        if (tick)
            return true;
        midiLastCC[ch][port] = cmd.arg1 & 0x7F;
        return true;
    case 0x0A: {
        // Polyphonic aftertouch on the held note.
        if (tick)
            return true;
        const uint8_t held = ts.midiHeldNote;
        if (!held || held > 0x80)
            return true;
        scheduleMidi(ts.midiPort, chb | ((uint32_t(held - 1) | (uint32_t(cmd.arg1) << 8)) << 8) | 0xA0);
        return true;
    }
    case 0x0D:
        // Channel pressure.
        if (tick)
            return true;
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1) << 8) | 0xD0);
        return true;
    case 0x0E:
        // Pan (CC 10).
        if (tick)
            return true;
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1) << 16) | 0xAB0);
        return true;
    case 0x0F:
        // FA / FB: hold pedal (CC 64) on / off.
        if (cmd.arg1 == 0xFA) {
            if (!tick)
                scheduleMidi(ts.midiPort, chb | 0x7F40B0);
        } else {
            if (cmd.arg1 != 0xFB)
                return false;
            if (!tick)
                scheduleMidi(ts.midiPort, chb | 0x40B0);
        }
        return true;
    case 0x17:
        // Volume (CC 7).
        if (tick)
            return true;
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1) << 16) | 0x7B0);
        return true;
    default:
        break;
    }

    if (c < 0x31 || c > 0x3F || tick)
        return true;

    // User-defined controller commands 0x31..0x3F (sub-song table): type
    // 0 CC 7-bit, 1 CC 7-bit (0..31 -> LSB controller), 2 / 3 RPN MSB /
    // LSB, 4 / 5 NRPN MSB / LSB, 6 CC 14-bit, 7 RPN 14-bit, 8 NRPN 14-bit.
    // An RPN / NRPN is only re-selected when the cache says it changed
    // (NRPNs cached with 0x4000 set).
    const MidiCmdDef& def = playingSong->curSubSong->midiCmd3x[size_t(c - 0x31)];
    const int32_t number = def.number;
    int32_t ctl = number;
    uint16_t& sel = midiParamCache[ch][port];
    const uint32_t value14 = uint32_t(cmd.arg2 + (cmd.arg1 << 8));

    auto selectRpn = [&] {
        if (sel != ctl) {
            scheduleMidi(ts.midiPort, chb | (uint32_t(number & 0x7F) << 16) | 0x64B0);
            scheduleMidi(ts.midiPort, chb | (uint32_t((ctl >> 7) & 0x7F) << 16) | 0x65B0);
            sel = uint16_t(ctl);
        }
    };
    auto selectNrpn = [&] {
        if (sel != number + 0x4000) {
            scheduleMidi(ts.midiPort, chb | (uint32_t(number & 0x7F) << 16) | 0x62B0);
            scheduleMidi(ts.midiPort, chb | (uint32_t((ctl >> 7) & 0x7F) << 16) | 0x63B0);
            sel = uint16_t(ctl + 0x4000);
        }
    };
    auto sendCC7 = [&] {
        scheduleMidi(ts.midiPort, chb | ((uint32_t(ctl) | (uint32_t(cmd.arg1 & 0x7F) << 8)) << 8) | 0xB0);
    };

    switch (def.type) {
    case 0:
        if (number <= 127)
            sendCC7();
        return true;
    case 1:
        if (uint32_t(number) <= 0x1F)
            ctl = number + 32;
        if (number <= 127)
            sendCC7();
        return true;
    case 2:
        selectRpn();
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1 & 0x7F) << 16) | 0x6B0);
        return true;
    case 3:
        selectRpn();
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1 & 0x7F) << 16) | 0x26B0);
        return true;
    case 4:
        selectNrpn();
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1 & 0x7F) << 16) | 0x6B0);
        return true;
    case 5:
        selectNrpn();
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg1 & 0x7F) << 16) | 0x26B0);
        return true;
    case 6:
        if (uint32_t(number) <= 0x1F) {
            // LSB on controller number + 32 first, then the MSB.
            scheduleMidi(ts.midiPort, chb | (uint32_t(number + 32) << 8) | (uint32_t(cmd.arg2 & 0x7F) << 16) | 0xB0);
            scheduleMidi(ts.midiPort, chb | ((uint32_t(ctl) | (2 * (value14 & 0x3F80))) << 8) | 0xB0);
            return true;
        }
        if (uint32_t(number - 64) <= 0x3F)
            sendCC7();
        return true;
    case 7:
        selectRpn();
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg2 & 0x7F) << 16) | 0x26B0);
        scheduleMidi(ts.midiPort, chb | ((value14 & 0x3F80) << 9) | 0x6B0);
        return true;
    case 8:
        selectNrpn();
        scheduleMidi(ts.midiPort, chb | (uint32_t(cmd.arg2 & 0x7F) << 16) | 0x26B0);
        scheduleMidi(ts.midiPort, chb | ((value14 & 0x3F80) << 9) | 0x6B0);
        return true;
    default:
        return true;
    }
}

// 0x489210
void Player::resetMidiState()
{
    for (size_t port = 0; port < size_t(MidiPorts); ++port) {
        for (size_t ch = 0; ch < size_t(MidiChannels); ++ch) {
            midiProgramCache[ch][port] = 0;
            midiBankCache[ch][port] = 0;
            midiPitchBend[ch][port] = 0x40000;
            midiLastCC[ch][port] = 0;
            midiParamCache[ch][port] = 0xFFFF;
        }
    }
}

// 0x489300
// Bank select / program change go out at once (if they changed); the
// note-on is queued and sent after the tick's commands
// (flushPendingMidiNotes / the end of doTick). Without a scheduler (an
// offline render, MED: no audio device) nothing is sent at all.
void Player::playMidiNote(int track, uint8_t note, const Instrument& ins)
{
    if (note > 0x7F || !scheduler)
        return;
    TrackState& ts = trackStates[size_t(track)];
    const SubSong& ss = *playingSong->curSubSong;
    const int64_t prod = int64_t(ts.volume) * int16_t(ss.songVolume) * ss.trackVolume[size_t(track)];
    int32_t vel = int32_t(prod) / 4096;
    if (vel < 0)
        vel = 0;
    ts.midiHeldNote = (ins.flags & InstrFlagNoMidiNoteOff) ? 0xFF : uint8_t(note + 1);
    const int8_t ch = int8_t(ins.midiChannel - 1);
    ts.midiChannel = ch;
    int32_t port = ins.outputPort;
    ts.midiPort = port;
    if (ins.type == InstrumentType::Vst) {
        port = ins.index | 0x80;
        ts.midiPort = port;
    }
    const int32_t prog = ins.midiProgram;
    const int32_t bank = ins.midiBank;
    const uint32_t chb = uint32_t(int32_t(ch));
    if (prog) {
        uint16_t& progCache = midiProgramCache[cacheCh(ch)][cachePort(port)];
        uint16_t& bankCache = midiBankCache[cacheCh(ch)][cachePort(port)];
        if (progCache != prog || (bank && bankCache != bank)) {
            if (bank) {
                scheduleMidi(port, chb | (uint32_t((bank - 1) & 0x3F80) << 9) | 0xB0);
                scheduleMidi(port, chb | (uint32_t((bank - 1) & 0x7F) << 16) | 0x20B0);
                bankCache = uint16_t(bank);
            }
            scheduleMidi(port, chb | (uint32_t(prog - 1) << 8) | 0xC0);
            progCache = uint16_t(prog);
        }
    }
    if (vel) {
        // MED had no bound on the 64-entry queue.
        if (pendingMidiCount < MaxPendingMidi) {
            pendingMidiPorts[size_t(pendingMidiCount)] = port;
            pendingMidiMsgs[size_t(pendingMidiCount)] = chb | ((uint32_t(note) | (uint32_t(vel) << 8)) << 8) | 0x90;
            ++pendingMidiCount;
        }
    } else {
        ts.midiHeldNote = 0xFF;
    }
}

// The port's (Player.h, stopAtRepeat).
void Player::noteEnteredPosition()
{
    if (!stopAtRepeat)
        return;
    std::lock_guard<std::recursive_mutex> g(playPos.lock);
    if (!enteredPositions.insert({playPos.sectionPos, playPos.playSeqPos, playPos.line}).second)
        repeatReached = true;
}

// 0x489520
void Player::play(Song* song, bool fromCursor, bool blockMode, bool startPlaying, bool offline)
{
    if (!song) {
        if (running)
            stop();
        return;
    }
    if (running) {
        if (fromCursor && !offline) {
            // Already running: only switch the sequencer on / off and the mode.
            if (!playing)
                playPos = song->curSubSong->position;
            playing = startPlaying;
            playPos.blockOnly = blockMode;
            host().notify(MainMsg::PlayState, 0, startPlaying ? intptr_t(!blockMode) + 1 : 0);
            return;
        }
        stop();
    }
    if (!offline && !mutexHeld) {
        bool expected = false;
        if (!g_playerMutexTaken.compare_exchange_strong(expected, true))
            throw OM_Error_Misc(loadStr(289));
        mutexHeld = true;
    }
    for (TrackState& ts : trackStates) {
        ts = TrackState{};
        ts.holdCounter = -1;
    }
    mixRateFromConfig(mixRateHz);
    const int32_t dev = Config::getValue(1506);
    bufferSize = Config::getValue(1501);
    if (!offline)
        setOutputDevice(dev);
    lineDelay = 0;
    playingSong = song;
    cmdBlock = 0;
    cmdLine = 0;
    jumpMode = 0;
    loopStartLine = 0;
    loopCount = 0;
    stopAtPlaySeqStop = false;
    repeatReached = false;
    enteredPositions.clear();
    SubSong* ss = song->curSubSong;
    numTracks = ss->numTracks;
    // The first doTick starts a new line at once.
    tick = ss->tempo.ticksPerLine;
    if (startPlaying) {
        PlayPosition p;
        p = ss->position;
        if (keepPositionOnce) {
            // the port's: play from exactly where the sub-song is (MIDI
            // continue / song position)
        } else if (blockMode) {
            if (!fromCursor)
                p.command(6);       // line 0
        } else if (fromCursor) {
            p.command(1);           // section start
        } else {
            p.command(0);           // song start
        }
        p.blockOnly = blockMode;
        ss->setPosition(p);
    }
    if (!running && app().midiOut) {
        app().midiOut->sendGMSystemOn(false);
        app().midiOut->resetRunningStatus();
    }
    keepPositionOnce = false;
    playPos = ss->position;
    noteEnteredPosition();
    setOutputBuffer(ss->mixGroups.get());
    midiStartPending = sendMidiStartStop;
    init(mixRateHz, numTracks, (ss->flags & 4) != 0, ss->masterVolume, (ss->flags & 8) != 0,
         unsigned(bufferSize), ss->tempo, !offline, ss->mixGroups.get());
    playing = startPlaying;
    intptr_t state = 0;
    if (playing)
        state = intptr_t(playPos.blockOnly != 1) + 1;
    host().notify(MainMsg::PlayState, 0, state);
}

// 0x489A50
void Player::queueNote(Song* song, uint8_t note, int track, int instr)
{
    std::lock_guard<std::recursive_mutex> g(noteQueueLock);
    if (noteQueueCount < NoteQueueSize) {
        for (NoteQueueEntry& e : noteQueue) {
            if (e.note)
                continue;
            e.note = note;
            e.instr = instr;
            e.track = track;
            ++noteQueueCount;
            break;
        }
    }
    if (!running)
        play(song, false, false, false, false);
}

// 0x489B20
void Player::playSamplePreview(Song* song, int ch, const Sample& s, int freq,
                               unsigned start, unsigned len, bool loop)
{
    previewPending = false;
    previewChannel = ch;
    if (&previewSample != &s)
        previewSample = s;   // shares the data (Sample::operator=, 0x47FAB0)
    previewFreq = freq;
    previewStart = start;
    previewLen = len;
    previewLoop = loop;
    previewPending = true;
    if (!running)
        play(song, false, false, false, false);
}

// 0x489BD0
void Player::updateMasterVolume()
{
    if (running && playingSong) {
        const SubSong& ss = *playingSong->curSubSong;
        buildVolumeTable(ss.masterVolume, (ss.flags & 8) != 0);
    }
}

// 0x489C10
// `note` is 0-based (the block's note - 1); 0x80..0x83 are the special
// notes 0x81..0x84 (instrument / fixed rates, Mixer::getNoteFrequency).
void Player::playNote(int track, uint8_t note, unsigned instr)
{
    Song* song = playingSong;
    if (instr >= unsigned(MaxInstruments)) {
        // MED read past the instrument array here and crashed below.
        debugTrace("No instrument in slot\n");
        return;
    }
    if (song->instruments[instr].type == InstrumentType::Sample && !song->samples[instr]) {
        debugTrace("No instrument in slot\n");
        return;
    }
    if (track >= MaxTracks) {
        debugTrace("Invalid track\n");
        return;
    }
    Instrument& ins = song->instruments[instr];
    if (ins.flags & InstrFlagDisabled) {
        debugTrace("Instrument disabled\n");
        stopChannel(unsigned(track));
        return;
    }
    TrackState& ts = trackStates[size_t(track)];

    // Instrument and sub-song transpose; out-of-range notes fold back by octaves.
    if (note < 0x80) {
        int32_t n = note + ins.transpose + song->curSubSong->playTranspose;
        if (n >= 128)
            n -= 12 * int32_t(uint32_t(n - 116) / 12u);
        if (n < 0)
            n = n + 12 * int32_t(uint32_t(-1 - n) / 12u) + 12;
        note = uint8_t(n);
    }

    // Note-off for the MIDI note still held on the track.
    const uint8_t held = ts.midiHeldNote;
    if (held && held <= 0x80) {
        scheduleMidi(ts.midiPort, chanBits(ts) | (uint32_t(held - 1) << 8) | 0x90);
        ts.midiHeldNote = 0;
    }

    // Note-off for the VST / HighLife note of the previous instrument.
    Instrument* prev = nullptr;
    if (ts.vstHeldInstr > 0 && uint32_t(ts.vstHeldInstr - 1) < uint32_t(MaxInstruments))
        prev = &song->instruments[size_t(ts.vstHeldInstr - 1)];
    if (prev) {
        if (prev->type == InstrumentType::Vst && prev->vstPlugin && ts.vstHeldNote) {
            int ch = prev->midiChannel - 1;
            if (ch < 0)
                ch = 0;
            else if (ch > 15)
                ch = 15;
            sendVstMidi(prev->vstPlugin, uint8_t(ch | 0x80), uint8_t(ts.vstHeldNote), 0);
            ts.vstHeldInstr = 0;
            ts.vstHeldNote = 0;
        } else if (prev->type == InstrumentType::HighLife) {
            if (prev->highLife)
                prev->highLife->noteOff(track);
        }
    }

    switch (ins.type) {
    case InstrumentType::Midi:
        debugTrace("MIDI instrument\n");
        playMidiNote(track, note, ins);
        ts.isMidi = true;
        return;
    case InstrumentType::Vst:
        if (ins.vstPlugin && !isDropped(track)) {
            int ch = ins.midiChannel;
            if (ch < 1)
                ch = 1;
            else if (ch > 16)
                ch = 16;
            uint8_t vel = ts.volume;
            if (vel > 0x7F)
                vel = 127;
            if (note > 0x7F)
                note = 127;
            else if (!note)
                note = 1;
            sendVstMidi(ins.vstPlugin, uint8_t((ch - 1) | 0x90), note, vel);
            ts.vstHeldInstr = int32_t(instr + 1);
            ts.vstHeldNote = note;
        }
        return;
    case InstrumentType::HighLife:
        if (ins.highLife && !(isDropped(track) && ins.highLife->hostedPluginActive())) {
            const SubSong& ss = *song->curSubSong;
            const int64_t prod = int64_t(ts.volume) * int16_t(ss.songVolume) * ss.trackVolume[size_t(track)];
            const int32_t vel = int32_t(prod) / 4096;
            if (vel > 0) {
                ins.highLife->noteOff(track);
                if (uint8_t(note - 1) <= 0x7D)
                    ins.highLife->noteOn(note, vel, track);
            }
        }
        return;
    default:
        break;
    }

    // Sample and synth instruments play on the mixer channel of the track.
    if (track > numTracks) {
        debugTrace("Out of channels\n");
        return;
    }
    // Notes 72..127 fold down into the 6-octave range.
    if (uint8_t(note - 72) <= 0x37) {
        int n = uint8_t(note - 72) / 12 + 1;
        do {
            note -= 12;
        } while (--n);
    }
    ts.decayLeft = ts.decay;
    ts.vibratoPhase = 0;
    ts.fadeSpeed = 0;
    ts.frequency = getNoteFrequency(uint8_t(note + 1), &ins);
    ts.isMidi = false;

    bool playSampleData = true;
    if (ins.type != InstrumentType::Synth) {
        ts.synthMode = 0;
    } else {
        if (ts.synthMode != 1)
            beginStream(unsigned(track));
        const Sample* s = song->samples[instr].get();
        if (s && s->data && s->data->length) {
            ts.synthMode = 2;   // hybrid: wave 0 is the sample
        } else {
            ts.synthMode = 1;
            playSampleData = false;
        }
    }
    if (playSampleData) {
        const Sample* s = song->samples[instr].get();
        if (s && s->data) {
            const SampleData& d = *s->data;
            playSample(unsigned(track), *s, ts.frequency, unsigned(ts.sampleOffset), unsigned(d.loopStart),
                       unsigned(d.loopEnd - d.loopStart),
                       uint8_t((ts.flags & 1) | (d.loop ? 2 : 0) | (d.pingPong ? 4 : 0)));
        }
    }

    // The sample editor's play marker follows the track playing its
    // instrument. (MED: only while the editor window, Song+10376, existed.)
    if (song->curInstrument == int32_t(instr))
        setPositionNotify(track, true, song->samples[instr].get());
    else if (posNotifyChannel == track)
        clearPositionNotify();

    if (ts.synthMode) {
        ts.synthArpBase = note;
        ts.synthArpStart = 0;
        ts.synthArpPos = 0;
        ts.wfCounter = 0;
        ts.volCounter = 0;
        ts.volTablePos = 0;
        if (!(ts.flags & 0x02))   // cmd 0x0E set the waveform position
            ts.wfTablePos = 0;
        ts.wfWait = 0;
        ts.volWait = 0;
        ts.synthVibPhase = 0;
        ts.synthVibWave = 0;
        ts.synthVibDepth = 0;
        ts.synthVibSpeed = 0;
        ts.synthPitchOffset = 0;
        ts.pitchSlide = 0;
        ts.volSlide = 0;
        const SynthSound* syn = ins.synth.get();
        ts.volSpeed = syn ? syn->volSpeed : 0;
        ts.wfSpeed = syn ? syn->wfSpeed : 0;
        ts.envelopeWave = 0;
    }
}

// 0x48AD90
// triggerMode is 2 here exactly when a MIDI note is held on the track
// (doTick's per-tick pass sets it): such tracks have no mixer output.
void Player::updateTrackOutput(const SubSong& ss, unsigned track)
{
    TrackState& ts = trackStates[track];
    if (ts.triggerMode)
        return;
    int32_t freq;
    if (ts.synthMode) {
        const uint32_t i = uint32_t(ts.instr);
        const Sample* wf = i < uint32_t(MaxInstruments) ? playingSong->samples[i].get() : nullptr;
        const Instrument* ins = playingSong->instrument(i);
        freq = runSynthSequences(track, ts, ins ? ins->synth.get() : nullptr, wf);
    } else {
        freq = ts.frequency;
    }
    setChannelFrequency(track, ts.vibratoAdjust + freq + ts.arpeggioAdjust);
    uint8_t vol;
    if (ts.synthVolume) {
        vol = uint8_t(ts.synthVolume - 1);
        ts.synthVolume = 0;
    } else {
        vol = ts.volume;
    }
    setChannelVolume(track, uint16_t(int32_t(vol) * int16_t(ss.songVolume) * ss.trackVolume[track] / 4096),
                     ss.trackPan[track]);
    ts.vibratoAdjust = 0;
    ts.arpeggioAdjust = 0;
}

// 0x48C930
// Keyboard / step playing of a whole line: each note is queued with the
// instrument in effect on its track; an empty cell (no note, no
// instrument) stops a track whose instrument has a hold time.
void Player::playBlockLine(Song* song, unsigned block, int line)
{
    if (!song)
        return;
    SubSong* ss = song->curSubSong;
    std::lock_guard<std::recursive_mutex> g(noteQueueLock);
    Block* b = block < ss->blocks.size() ? ss->blocks[block].get() : nullptr;
    if (!b)
        return;   // MED dereferenced it
    for (int t = 0; t < b->numTracks; ++t) {
        const NoteCell& c = b->note(line, t);
        if (c.note) {
            if (c.note <= 0x84) {
                const int in = b->effectiveInstr(line, t);
                if (in)
                    queueNote(song, c.note, t, in - 1);
            }
        } else if (!c.instr) {
            const int in = b->effectiveInstr(line, t);
            if (in) {
                const Instrument* ins = song->instrument(unsigned(in - 1));
                if (ins && ins->hold)
                    stopChannel(unsigned(t));
            }
        }
    }
}

} // namespace med
