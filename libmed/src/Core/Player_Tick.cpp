// Player::doTick (0x48AED0): one sequencer tick, called by Mixer::fillBuffer
// (vtable +12) at every tick boundary of the render.
//
// Order of a tick, as MED does it:
//   1. notes queued by the UI (queueNote / playBlockLine) and a pending
//      sample preview start;
//   2. not playing: only the track outputs are refreshed;
//   3. MIDI clock; tick counter; at a new line (unless a line delay is
//      running): read the line's notes and instruments, run the tick-0
//      commands, trigger the notes, post the position, then move the play
//      position (jump / loop / next line); the look-ahead that extends
//      hold times over the following line;
//   4. every tick: hold / release / fade of each track, then the per-tick
//      commands of the line being played (cmdLine), the filter sweep, the
//      track outputs and the queued MIDI note-ons.
//
// Locks, in MED's order: the sub-song's position lock, the song lock
// (AppState::songLock), the note queue lock.
//
// The frequency arithmetic uses MED's constants: 916363520 / freq is the
// Amiga-style period used by the slides and portamento, 3579545 / freq the
// one used by vibrato.
#include "med/Player.h"

#include "med/AppState.h"
#include "med/FXPlugin.h"
#include "med/Filter.h"
#include "med/HighLife.h"
#include "med/Host.h"
#include "med/MidiOut.h"
#include "med/MixGroup.h"
#include "Vst/aeffect.h"

namespace med {

namespace {

constexpr int32_t SlidePeriodBase = 916363520;
constexpr int32_t VibratoPeriodBase = 3579545;

void sendVstNoteOff(FXPlugin* plugin, int chan0, uint8_t note)
{
    VstMidiEvent ev{};
    ev.type = kVstMidiType;
    ev.byteSize = 32;
    ev.midiData[0] = char(uint8_t(chan0 | 0x80));
    ev.midiData[1] = char(note);
    plugin->sendMidiEvent(&ev);
}

// Sysex messages still waiting to be sent (MED: g_app+20584, the MIDI
// out sysex queue's pending count). 0x0F F7 waits for them.
bool sysexPending()
{
    const AppState& a = app();
    return a.midiOut && a.midiOut->sysexSender.pendingCount() != 0;
}

// Note + track transpose + sub-song transpose, folded into 1..127 by
// octaves (portamento target, 0x0F FD).
uint8_t transposedNote(uint8_t note, const TrackState& ts, const SubSong& ss)
{
    if (note >= 0x80)
        return note;
    int32_t n = note + ts.transpose + ss.playTranspose;
    if (n >= 128)
        n -= 12 * int32_t(uint32_t(n - 116) / 12u);
    if (n < 1)
        n = n + 12 * int32_t(uint32_t(-n) / 12u) + 12;
    return uint8_t(n);
}

const Block* blockAt(const SubSong& ss, int32_t idx)
{
    return uint32_t(idx) < ss.blocks.size() ? ss.blocks[uint32_t(idx)].get() : nullptr;
}

} // namespace

// 0x48AED0
void Player::doTick()
{
    if (!playingSong || !playingSong->curSubSong)
        return;
    SubSong& ss = *playingSong->curSubSong;
    std::lock_guard<std::recursive_mutex> posLock(ss.position.lock);
    std::lock_guard<std::recursive_mutex> songLock(app().songLock);

    auto lockedLine = [this] {
        std::lock_guard<std::recursive_mutex> g(playPos.lock);
        return playPos.line;
    };
    auto lockedBlock = [this] {
        std::lock_guard<std::recursive_mutex> g(playPos.lock);
        return playPos.block;
    };
    auto groupOf = [&ss](int track) -> MixGroup* {
        if (!ss.mixGroups)
            return nullptr;
        return ss.mixGroups->group(ss.mixGroups->trackGroup[size_t(track)]);
    };

    // ---- 1. notes from the UI ----
    if (noteQueueCount != 0) {
        std::lock_guard<std::recursive_mutex> q(noteQueueLock);
        // Only the newest note per track survives. The dropped entries are
        // not taken off noteQueueCount (MED's bug, kept).
        for (int i = NoteQueueSize - 1; i >= 1; --i) {
            if (!noteQueue[size_t(i)].note)
                continue;
            const int32_t track = noteQueue[size_t(i)].track;
            for (int k = i - 1; k >= 0; --k)
                if (noteQueue[size_t(k)].track == track)
                    noteQueue[size_t(k)].note = 0;
        }
        for (NoteQueueEntry& e : noteQueue) {
            if (!e.note)
                continue;
            TrackState& ts = trackStates[size_t(e.track)];
            ts.triggerMode = 0;
            const uint8_t n = e.note;
            if (n < 0x81 || n > 0x84) {
                ts.note = n;
                if (n > 0x7F)
                    ts.note = 0;
            } else {
                ts.note = n;
            }
            if (ts.note)
                ts.lastNote = ts.note;
            ts.instr = e.instr;
            const Instrument* ins = playingSong->instrument(uint32_t(ts.instr));
            if (ins) {   // MED: no check (null dereference)
                ts.volume = uint8_t(ins->volume);
                ts.hold = ins->hold;
                ts.decay = ins->decay;
                ts.transpose = ins->transpose;
                ts.fineTune = ins->fineTune;
            }
            ts.sampleOffset = 0;
            ts.flags = 0;
            playNote(e.track, uint8_t(ts.note - 1), unsigned(ts.instr));
            e.note = 0;
            --noteQueueCount;
            if (!playing)
                flushPendingMidiNotes();
        }
    }

    // ---- sample preview (playSamplePreview) ----
    if (previewPending) {
        previewPending = false;
        playSampleRange(unsigned(previewChannel), previewSample, previewFreq, previewStart, previewLen, previewLoop);
        trackStates[size_t(previewChannel)].frequency = previewFreq;
        trackStates[size_t(previewChannel)].volume = 127;
        // MED: only while the sample editor window (Song+10376) existed.
        const Sample* cur = uint32_t(playingSong->curInstrument) < uint32_t(MaxInstruments)
                                ? playingSong->samples[size_t(playingSong->curInstrument)].get() : nullptr;
        if (cur && cur->data == previewSample.data)
            setPositionNotify(previewChannel, true, &previewSample);
        else
            clearPositionNotify();
    }

    // ---- 2. idle (preview only) ----
    if (!playing) {
        for (int i = 0; i < ss.numTracks; ++i)
            updateTrackOutput(ss, unsigned(i));
        return;
    }

    // ---- 3. the line ----
    const int32_t line = lockedLine();
    if (sendMidiClock) {
        if (midiStartPending) {
            midiStartPending = false;
            scheduleMidiAllPorts(0xFA);
        }
        scheduleMidiAllPorts(0xF8);
    }
    if (++tick == (ss.tempo.ticksPerLine >> 1))
        scheduleSyncMarker();

    if (tick >= int32_t(ss.tempo.ticksPerLine)) {
        const Block* blk = blockAt(ss, lockedBlock());
        tick = 0;
        if (stopAtPlaySeqStop) {
            stopRequested = true;
            host().notify(MainMsg::PlayState, 0, 0);
        }
        const int32_t delay = lineDelay;
        if (!delay || (lineDelay = delay - 1, delay == 1)) {
            if (!blk)
                return;   // MED dereferenced the missing block
            if (repeatReached) {   // the port's: the song's end (stopAtRepeat)
                stopRequested = true;
                return;
            }
            // Notes and instrument numbers of the new line.
            for (int t = 0; t < blk->numTracks; ++t) {
                TrackState& ts = trackStates[size_t(t)];
                if (!trackEnabled[size_t(t)]) {
                    ts.triggerMode = 2;
                    continue;
                }
                ts.triggerMode = 0;
                const NoteCell& cell = blk->notes[size_t(t + line * blk->numTracks)];
                const uint8_t n = cell.note;
                bool setLast = true;
                if (n < 0x81 || n > 0x84) {
                    ts.note = n;
                    if (n > 0x7F) {
                        ts.note = 0;
                        setLast = false;
                    }
                } else {
                    ts.note = n;
                }
                if (setLast && n)
                    ts.lastNote = n;
                const uint8_t in = cell.instr;
                if (in && in <= 0x3F) {
                    ts.instr = in - 1;
                    const Instrument* ins = playingSong->instrument(uint32_t(ts.instr));
                    if (ins) {
                        ts.volume = uint8_t(ins->volume);
                        ts.hold = ins->hold;
                        ts.decay = ins->decay;
                        ts.transpose = ins->transpose;
                        ts.fineTune = ins->fineTune;
                    }
                    ts.sampleOffset = 0;
                    ts.flags = 0;
                }
                if (cell.note == 0x80)
                    ts.flags |= 0x04;   // note off
            }

            // Tick-0 commands of the new line.
            for (int page = 0; page < blk->numCmdPages; ++page) {
                for (int t = 0; t < blk->numTracks; ++t) {
                    TrackState& ts = trackStates[size_t(t)];
                    if (ts.triggerMode == 1)
                        continue;
                    const CmdCell& cell = blk->cmdPages[size_t(page)][size_t(t + blk->numTracks * line)];
                    const uint8_t arg1 = cell.arg1;
                    const uint16_t arg16 = uint16_t(cell.arg2 + (arg1 << 8));
                    switch (cell.cmd) {
                    case 0x03:
                        // Portamento: target = the line's note, which is not triggered.
                        if (ts.note)
                            ts.portaTarget = getNoteFrequency(transposedNote(ts.note, ts, ss),
                                                              playingSong->instrument(uint32_t(ts.instr)));
                        if (arg16)
                            ts.portaSpeed = arg16;
                        ts.triggerMode = 2;
                        break;
                    case 0x08: {
                        // Hold / decay (MIDI instruments: hold only, whole byte).
                        const Instrument* ins = playingSong->instrument(uint32_t(ts.instr));
                        if (ins && ins->type == InstrumentType::Midi) {
                            ts.hold = arg1;
                        } else {
                            ts.hold = arg1 & 0xF;
                            ts.decay = arg1 >> 4;
                        }
                        break;
                    }
                    case 0x09:
                        ss.setTicksPerLine(arg1 <= 0x20 ? arg1 : 32);
                        break;
                    case 0x0B:
                        jumpMode = 3;
                        jumpTarget = arg1;
                        break;
                    case 0x0C:
                        // Volume; bit 7 also sets the instrument's default volume.
                        if (arg1 >= 0x80) {
                            const uint8_t v = arg1 & 0x7F;
                            ts.volume = v;
                            if (Instrument* ins = playingSong->instrument(uint32_t(ts.instr)))
                                ins->setVolume(v);
                        } else {
                            ts.volume = arg1;
                        }
                        break;
                    case 0x0E:
                        ts.flags |= 0x02;
                        ts.wfTablePos = arg1;
                        break;
                    case 0x0F:
                        if (arg1 > 0xF7) {
                            switch (arg1) {
                            case 0xFD:
                                // Set the pitch to the line's note without triggering it.
                                if (ts.note)
                                    ts.frequency = getNoteFrequency(transposedNote(ts.note, ts, ss),
                                                                    playingSong->instrument(uint32_t(ts.instr)));
                                break;
                            case 0xFE:
                                // Stop the song.
                                stopAtPlaySeqStop = true;
                                playing = false;
                                host().notify(MainMsg::PlayState, 0, 0);
                                break;
                            case 0xFF:
                                stopChannel(unsigned(t));
                                break;
                            default:
                                break;   // F8..FC: nothing here
                            }
                        } else if (arg1 == 0xF7) {
                            if (sysexPending())
                                lineDelay = 2;
                        } else {
                            switch (arg1) {
                            case 0x00:
                                jumpMode = 1;
                                jumpTarget = 0;
                                break;
                            case 0xF2:
                            case 0xF4:
                            case 0xF5:
                                // Delayed note: not triggered now (the per-tick pass plays it).
                                ts.holdCounter = ts.hold;
                                if (!ts.hold)
                                    ts.holdCounter = -1;
                                ts.triggerMode = 2;
                                break;
                            default:
                                if (arg1 <= 0xF0)
                                    ss.setTempo(arg1);
                                break;
                            }
                        }
                        break;
                    case 0x10:
                        // Send MIDI message dump arg1.
                        if (arg1 < ss.midiDumps.size()) {
                            if (const MidiDump* d = ss.midiDumps[arg1].get())
                                scheduleMidiSysex(ts.midiPort, d);
                        }
                        break;
                    case 0x15:
                        if (int8_t(arg1) >= -8 && int8_t(arg1) <= 7)
                            ts.fineTune = int8_t(arg1);
                        break;
                    case 0x16:
                        // Loop: 00 sets the start, xx repeats xx times.
                        if (!arg1) {
                            loopStartLine = line;
                            break;
                        }
                        if (!loopCount) {
                            loopCount = arg1;
                        } else {
                            const int32_t old = loopCount;
                            loopCount = old - 1;
                            if (old == 1)
                                break;
                        }
                        jumpTarget = loopStartLine;
                        jumpMode = 2;
                        break;
                    case 0x19:
                        ts.sampleOffset = int32_t(arg16) << 8;
                        break;
                    case 0x1C:
                        if (arg1 <= 0x80) {
                            if (Instrument* ins = playingSong->instrument(uint32_t(ts.instr)))
                                ins->setMidiPreset(arg1);
                        }
                        break;
                    case 0x1D:
                        jumpMode = 1;
                        jumpTarget = arg1;
                        break;
                    case 0x1E:
                        if (!lineDelay)
                            lineDelay = arg1 + 1;
                        break;
                    case 0x1F:
                        // Note delay / retrigger: played by the per-tick pass.
                        ts.holdCounter = ts.hold;
                        if (!ts.hold)
                            ts.holdCounter = -1;
                        ts.triggerMode = 2;
                        break;
                    case 0x20:
                        if (!arg16)
                            ts.flags |= 0x01;   // play backwards
                        break;
                    case 0x23:
                        // Filter sweep to (arg1 + 1) << 8 at 20 * arg2 per tick.
                        if (arg16) {
                            ts.filterSweepTarget = (cell.arg1 + 1) << 8;
                            ts.filterSweepSpeed = uint16_t(20 * cell.arg2);
                            ts.filterSweepValue = 0;
                        } else {
                            ts.filterSweepTarget = 0;
                        }
                        break;
                    case 0x24:
                        // Mix group filter cutoff (Hz); 0 = filter off.
                        if (MixGroup* g = groupOf(t)) {
                            if (arg16) {
                                g->cutoff = arg16;
                                g->filterOn = true;
                                g->filterDirty = true;
                            } else {
                                g->filterOn = false;
                                g->cutoff = 0;
                                g->filterDirty = false;
                            }
                        }
                        ts.filterSweepTarget = 0;
                        break;
                    case 0x25:
                        // Resonance (arg >> 4); low nibble 1 low pass, 2 high pass.
                        if (MixGroup* g = groupOf(t)) {
                            g->setResonance(arg16 >> 4);
                            const uint8_t type = arg16 & 0xF;
                            if (type == 1) {
                                g->filterType = 0;
                                g->filterDirty = true;
                            } else if (type == 2) {
                                g->filterType = 1;
                                g->filterDirty = true;
                            }
                        }
                        break;
                    case 0x2E:
                        if (uint8_t(arg1 + 16) <= 0x20)
                            ss.setTrackPan(t, int8_t(arg1));
                        break;
                    default:
                        break;
                    }
                }
            }

            // Trigger the line's notes.
            for (int t = 0; t < blk->numTracks; ++t) {
                TrackState& ts = trackStates[size_t(t)];
                if (ts.triggerMode == 2 || !ts.note)
                    continue;
                ts.holdCounter = ts.hold ? ts.hold : -1;
                playNote(t, uint8_t(ts.note - 1), unsigned(ts.instr));
            }

            schedulePositionUpdate(playPos);
            cmdLine = line;
            cmdBlock = lockedBlock();
            if (!stopAtPlaySeqStop) {
                switch (jumpMode) {
                case 1:
                    playPos.nextPlaySeqPosAtLine(jumpTarget, onStopPlayCallback);
                    noteEnteredPosition();
                    jumpMode = 0;
                    break;
                case 2:
                    playPos.setLine(jumpTarget);
                    jumpMode = 0;
                    break;
                case 3:
                    playPos.restartAt(jumpTarget, onStopPlayCallback);
                    noteEnteredPosition();
                    jumpMode = 0;
                    break;
                default:
                    playPos.advanceLine(onStopPlayCallback);
                    if (lockedLine() == 0)   // past the block's end
                        noteEnteredPosition();
                    break;
                }
            }
            blk = blockAt(ss, lockedBlock());
        }

        // Look ahead at the next line: an instrument number without a note,
        // or a note with portamento (0x03 on command page 0), keeps the
        // held notes going for another line.
        const int32_t nextLine = lockedLine();
        if (blk) {
            for (int t = 0; t < blk->numTracks; ++t) {
                TrackState& ts = trackStates[size_t(t)];
                if (ts.holdCounter < 0)
                    continue;
                const size_t idx = size_t(blk->numTracks * nextLine + t);
                const NoteCell& cell = blk->notes[idx];
                bool extend;
                if (!cell.note)
                    extend = cell.instr != 0;
                else
                    extend = blk->cmdPages[0][idx].cmd == 3;
                if (extend)
                    ts.holdCounter += ss.tempo.ticksPerLine;
            }
        }
    }

    // ---- 4. every tick ----
    const int32_t numBlocks = int32_t(ss.blocks.size());
    if (uint32_t(cmdBlock) >= uint32_t(numBlocks))
        cmdBlock = numBlocks - 1;
    const Block* cblk = blockAt(ss, cmdBlock);
    if (!cblk)
        return;   // MED dereferenced it

    // Hold, release and fade.
    for (int t = 0; t < cblk->numTracks; ++t) {
        TrackState& ts = trackStates[size_t(t)];
        const Instrument* ins = playingSong->instrument(uint32_t(ts.instr));
        if (ts.flags & 0x04) {
            // Note off: release the VST / HighLife note of the instrument
            // that started it.
            const Instrument* held = nullptr;
            if (ts.vstHeldInstr > 0 && uint32_t(ts.vstHeldInstr - 1) < uint32_t(MaxInstruments))
                held = &playingSong->instruments[size_t(ts.vstHeldInstr - 1)];
            if (held) {
                if (held->type == InstrumentType::Vst && held->vstPlugin && ts.vstHeldNote) {
                    int ch = held->midiChannel - 1;
                    if (ch < 0)
                        ch = 0;
                    else if (ch > 15)
                        ch = 15;
                    sendVstNoteOff(held->vstPlugin, ch, uint8_t(ts.vstHeldNote));
                } else if (held->type == InstrumentType::HighLife) {
                    if (held->highLife)
                        held->highLife->noteOff(t);
                }
            }
            ts.vstHeldInstr = 0;
            ts.vstHeldNote = 0;
        }
        if (ins) {   // MED: no check (null dereference)
            if (ins->type == InstrumentType::HighLife && ins->highLife) {
                if (ts.flags & 0x04)
                    ins->highLife->noteOff(t);
            } else if (ins->type == InstrumentType::Vst && ins->vstPlugin && (ts.flags & 0x04)) {
                // vstHeldNote was cleared just above, so this never sends
                // (MED's code, kept).
                int ch = ins->midiChannel;
                if (ch < 1)
                    ch = 1;
                else if (ch > 16)
                    ch = 16;
                if (ts.vstHeldNote) {
                    sendVstNoteOff(ins->vstPlugin, ch - 1, uint8_t(ts.vstHeldNote));
                    if (ts.vstHeldInstr - 1 == ts.instr) {
                        ts.vstHeldInstr = 0;
                        ts.vstHeldNote = 0;
                    }
                }
            }
        }

        const uint8_t midiHeld = ts.midiHeldNote;
        if (midiHeld && midiHeld <= 0x80) {
            // A MIDI note is held: no mixer output; release at note off or
            // when the hold runs out.
            const uint8_t fl = ts.flags;
            ts.triggerMode = 2;
            bool release = (fl & 0x04) != 0;
            if (!release && ts.holdCounter >= 0) {
                --ts.holdCounter;
                release = ts.holdCounter < 0;
            }
            if (release) {
                ts.flags = fl & 0xFB;
                stopChannel(unsigned(t));
            }
        } else {
            const uint8_t fl = ts.flags;
            bool release = (fl & 0x04) != 0;
            if (!release && ts.holdCounter >= 0) {
                --ts.holdCounter;
                release = ts.holdCounter < 0;
            }
            if (release) {
                ts.flags = fl & 0xFB;
                if (ts.synthMode == 0) {
                    // Sample: fade out by 2 * decay per tick, or cut.
                    ts.fadeSpeed = 2 * ts.decayLeft;
                    if (!ts.fadeSpeed)
                        stopChannel(unsigned(t));
                } else {
                    // Synth: jump to the volume table's release position.
                    ts.volTablePos = ts.decayLeft;
                    ts.volWait = 0;
                }
            }
            const uint32_t fade = uint32_t(ts.fadeSpeed);
            if (fade) {
                if (ts.volume <= fade) {
                    ts.volume = 0;
                    ts.fadeSpeed = 0;
                } else {
                    ts.volume = uint8_t(ts.volume - fade);
                }
            }
            ts.triggerMode = 0;
        }
    }

    // Per-tick commands of the line being played.
    if (cmdLine >= cblk->numLines)
        cmdLine = cblk->numLines - 1;
    for (int page = 0; page < cblk->numCmdPages; ++page) {
        for (int t = 0; t < cblk->numTracks; ++t) {
            TrackState& ts = trackStates[size_t(t)];
            if (ts.triggerMode == 1)
                continue;
            const CmdCell& cell = cblk->cmdPages[size_t(page)][size_t(t + cblk->numTracks * cmdLine)];
            if (ts.isMidi && doMidiCommand(ts, cell))
                continue;
            runTickCommand(ss, t, ts, cell);
        }
    }

    for (int t = 0; t < cblk->numTracks; ++t)
        updateTrackOutput(ss, unsigned(t));
    for (int i = 0; i < pendingMidiCount; ++i)
        scheduleMidi(pendingMidiPorts[size_t(i)], pendingMidiMsgs[size_t(i)]);
    pendingMidiCount = 0;
}

// Part of doTick (0x48AED0, the second command switch): one command of
// the line being played, on every tick, then the filter sweep.
void Player::runTickCommand(SubSong& ss, int track, TrackState& ts, const CmdCell& cell)
{
    const uint8_t arg1 = cell.arg1;
    const uint8_t arg2 = cell.arg2;
    const bool amigaSlides = (ss.flags & 0x02) != 0;   // no slides on tick 0

    // Retrigger the line's note (0x0F F1..F5, 0x1F). A running hold is
    // extended by `extend` ticks; an expired one restarts.
    auto retrigger = [&](int32_t extend) {
        if (ts.holdCounter >= 0)
            ts.holdCounter += extend;
        else
            ts.holdCounter = ts.hold ? ts.hold : -1;
        playNote(track, uint8_t(ts.note - 1), unsigned(ts.instr));
    };
    // Period slide: freq = base / (base / freq + delta).
    auto periodSlide = [&](int32_t delta) {
        const int32_t f = ts.frequency;
        if (f <= 0)
            return;
        const int32_t p = SlidePeriodBase / f + delta;
        if (p > 0)
            ts.frequency = SlidePeriodBase / p;
    };
    auto portamento = [&] {
        const int32_t target = ts.portaTarget;
        if (!target)
            return;
        int32_t f = ts.frequency;
        if (f <= 0)
            return;
        const int32_t period = SlidePeriodBase / f;
        const int32_t speed = ts.portaSpeed;
        if (f <= target) {
            if (period <= speed)
                f = target;
            else
                f = SlidePeriodBase / (period - speed);
            if (f >= target) {
                ts.portaTarget = 0;
                f = target;
            }
        } else {
            const int32_t p = speed + period;
            if (p) {
                f = SlidePeriodBase / p;
                if (f <= target) {
                    ts.portaTarget = 0;
                    ts.frequency = target;
                    return;
                }
            }
        }
        ts.frequency = f;
    };
    auto vibrato = [&] {
        const int32_t f = ts.frequency;
        int32_t p = 0;
        if (f > 0) {
            p = VibratoPeriodBase / f
                + ((ts.vibratoDepth * g_synthVibratoWave[size_t((ts.vibratoPhase >> 2) & 0x1F)]) >> (ts.vibratoShift + 8));
            if (p > 0)
                ts.vibratoAdjust = VibratoPeriodBase / p - f;
        }
        const uint8_t speed = ts.vibratoSpeed;
        const uint8_t depth = ts.vibratoDepth;
        ts.vibratoPhase = uint16_t(ts.vibratoPhase + speed);
        // Traced on every tick in MED's release build too.
        debugTrace("Vibrato settings, adjust=%d, speed=%d, offset=%d, shift=%d, size=%d\n",
                   ts.vibratoAdjust, speed, ts.vibratoPhase, ts.vibratoShift, depth);
    };
    auto volumeSlide = [&] {
        if (arg1 & 0xF0) {
            ts.volume = uint8_t(ts.volume + 2 * (arg1 >> 4));
            if (ts.volume > 0x7F)
                ts.volume = 127;
        } else {
            const uint8_t v = ts.volume;
            if (2 * (arg1 & 0xF) <= v)
                ts.volume = uint8_t(v - 2 * (arg1 & 0xF));
            else
                ts.volume = 0;
        }
    };

    switch (cell.cmd) {
    case 0x00: {
        // Arpeggio: base, +hi nibble, +lo nibble on ticks 0, 1, 2 (mod 3).
        if (!arg2)
            break;
        uint8_t n = ts.lastNote;
        if (n > 0x80)
            break;
        const int32_t phase = tick % 3;
        if (phase == 0)
            n = uint8_t(n + (arg2 >> 4));
        else if (phase == 1)
            n = uint8_t(n + (arg2 & 0xF));
        const uint8_t idx = uint8_t(uint8_t(ss.playTranspose) + uint8_t(ts.transpose) - 1 + n);
        const auto& row = noteFreq[size_t(ts.fineTune + 8)];
        const int32_t freq = idx <= 0x47 ? row[idx] : row[NoteFreqNotes - 1];
        ts.arpeggioAdjust = freq - ts.frequency;
        break;
    }
    case 0x01:
        // Slide up (tick 0 too unless Amiga slides).
        if (tick || !amigaSlides)
            periodSlide(-int32_t(uint16_t(arg2 + (arg1 << 8))));
        break;
    case 0x02:
        if (tick || !amigaSlides)
            periodSlide(int32_t(uint16_t(arg2 + (arg1 << 8))));
        break;
    case 0x03:
        if (!tick && amigaSlides)
            break;
        portamento();
        break;
    case 0x04:
    case 0x14:
        // Vibrato (0x14: half depth): tick 0 sets depth / speed.
        ts.vibratoShift = cell.cmd == 0x04 ? 5 : 6;
        if (!tick && arg1) {
            if (arg1 & 0xF)
                ts.vibratoDepth = arg1 & 0xF;
            const uint8_t s = arg1 >> 4;
            if (s)
                ts.vibratoSpeed = uint8_t(2 * s);
        }
        vibrato();
        break;
    case 0x05:
    case 0x06:
    case 0x0A:
    case 0x0D:
        // Volume slide; 05 with portamento, 06 with vibrato.
        if (!tick && amigaSlides)
            break;
        volumeSlide();
        if (cell.cmd == 0x06)
            vibrato();
        else if (cell.cmd == 0x05)
            portamento();
        break;
    case 0x0F:
        switch (arg1) {
        case 0xF1:
        case 0xF2:
            // Play twice / delay half a line: tick 3.
            if (tick == 3 && ts.note)
                retrigger(3);
            break;
        case 0xF3:
            // Play three times: ticks 2 and 4.
            if ((tick == 2 || tick == 4) && ts.note)
                retrigger(tick);
            break;
        case 0xF4:
            // Delay one third.
            if (ss.tempo.ticksPerLine / 3 == tick && ts.note)
                retrigger(tick);
            break;
        case 0xF5:
            // Delay two thirds.
            if (2 * ss.tempo.ticksPerLine / 3 == tick && ts.note)
                retrigger(tick);
            break;
        case 0xF7:
            // Wait for the queued sysex messages.
            if (!tick && sysexPending())
                ++lineDelay;
            break;
        default:
            break;
        }
        break;
    case 0x11:
        // Fine slide up / down: tick 0 only.
        if (!tick)
            periodSlide(-int32_t(uint16_t(arg2 + (arg1 << 8))));
        break;
    case 0x12:
        if (!tick)
            periodSlide(int32_t(uint16_t(arg2 + (arg1 << 8))));
        break;
    case 0x13:
        // Pitch offset during the first three ticks.
        if (tick < 3)
            ts.vibratoAdjust = -int32_t(arg1);
        break;
    case 0x18:
        // Cut the note at tick arg1.
        if (tick == arg1)
            ts.volume = 0;
        break;
    case 0x1A: {
        // Fine volume up / down (arg2 >= 0x80 adds / takes one more).
        if (!tick) {
            const uint8_t d = uint8_t(arg1 + (arg2 >= 0x80));
            const uint8_t v = ts.volume;
            ts.volume = d + v >= 127 ? 127 : uint8_t(d + v);
        }
        break;
    }
    case 0x1B: {
        if (!tick) {
            const uint8_t d = uint8_t(arg1 - (arg2 >= 0x80));
            const uint8_t v = ts.volume;
            ts.volume = v <= d ? 0 : uint8_t(v - d);
        }
        break;
    }
    case 0x1F: {
        // Hi nibble: delay the note by that many ticks; lo nibble:
        // retrigger every that many ticks.
        const int32_t delay = arg1 >> 4;
        if (delay && tick < delay)
            break;
        if (delay && tick == delay) {
            if (ts.note)
                retrigger(tick);
            break;
        }
        const int32_t every = arg1 & 0xF;
        if (every && !(tick % every) && ts.note)
            retrigger(tick);
        break;
    }
    case 0x20:
        // Sample offset relative to the playing position (signed).
        if (!tick && arg1)
            seekChannelRelative(track, int16_t(arg2 + (arg1 << 8)));
        break;
    case 0x21: {
        // Pitch up / down by arg1 / 2048 per tick.
        int32_t f = ((ts.frequency * arg1) >> 11) + ts.frequency;
        ts.frequency = f > 0xFFFF ? 0xFFFF : f;
        break;
    }
    case 0x22: {
        const int32_t f = ts.frequency;
        const int32_t d = (f * arg1) >> 11;
        ts.frequency = d + 1 >= f ? 1 : f - d;
        break;
    }
    case 0x29:
        // Play from arg1 / arg2 (16 if 0) of the sample.
        if (!tick) {
            const Sample* s = uint32_t(ts.instr) < uint32_t(MaxInstruments)
                                  ? playingSong->samples[size_t(ts.instr)].get() : nullptr;
            const uint8_t div = arg2 ? arg2 : 16;
            if (s && s->data && arg1 < div)
                setChannelPosition(track, int(uint32_t(s->data->length) * arg1 / div));
        }
        break;
    default:
        break;
    }

    // Filter sweep (cmd 0x23) of the track's mix group.
    if (ts.filterSweepTarget) {
        MixGroup* g = ss.mixGroups ? ss.mixGroups->group(ss.mixGroups->trackGroup[size_t(track)]) : nullptr;
        if (!g)
            return;   // MED dereferenced it
        if (!ts.filterSweepValue) {
            const int32_t v = int32_t(Filter::freqToValue(unsigned(g->cutoff)));
            ts.filterSweepValue = v <= 1 ? 1 : v;
        }
        const int32_t cur = ts.filterSweepValue;
        const int32_t target = ts.filterSweepTarget;
        if (cur <= target) {
            if (cur >= target) {
                ts.filterSweepTarget = 0;
            } else {
                const int32_t n = ts.filterSweepSpeed + cur;
                ts.filterSweepValue = n > target ? target : n;
                if (ts.filterSweepValue > 0x10000)
                    ts.filterSweepValue = 0x10000;
            }
        } else {
            const int32_t n = cur - ts.filterSweepSpeed;
            ts.filterSweepValue = n < target ? target : n;
            if (ts.filterSweepValue < 0)
                ts.filterSweepValue = 0;
        }
        g->cutoff = Filter::valueToFreq(ts.filterSweepValue);
        g->filterOn = true;
        g->filterDirty = true;
    }
}

} // namespace med
