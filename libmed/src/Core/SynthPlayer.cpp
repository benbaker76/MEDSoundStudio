// Player::runSynthSequences (0x48A590): the synth sound sequencer, run once
// per tick per synth track by Player::updateTrackOutput. Declared in
// med/Player.h (core.player); implemented by core.synth.
#include "med/Host.h"
#include "med/Player.h"
#include "med/SynthTable.h"

#include <array>
#include <string>

namespace med {

namespace {

// MED read the tables at any position a JMP / JWS / JVS byte or the
// arpeggio scan led to, past the 128 bytes included (the rest of the
// SynthSound, then the heap). Outside the table this reads END (0xFF).
inline uint8_t tableByte(const std::array<uint8_t, SynthSound::TableLength>& t, int32_t i)
{
    return uint32_t(i) < uint32_t(t.size()) ? t[size_t(i)] : uint8_t(0xFF);
}

// PostMessage(mainWnd, 0x810F, 0, loadStr(id)): MED passed its cached
// string; the text is kept here so the pointer stays valid for the host.
void postSynthError(int strId)
{
    static std::array<std::string, 3> texts;   // 279, 280, 281
    std::string& text = texts[size_t(strId - 279)];
    text = loadStr(strId);
    host().notify(MainMsg::ErrorText, 0, reinterpret_cast<intptr_t>(text.c_str()));
}

} // namespace

// 0x48A590. Returns the frequency to play (Hz): the arpeggio note's or
// ts.frequency, moved by the pitch slide and vibrato in period space.
// Errors (posted once until synthErrorShown is reset): 279 a table loops
// without halting (127 commands in one step), 280 a missing waveform,
// 281 wave 0 of a hybrid used as envelope / vibrato wave.
int Player::runSynthSequences(unsigned track, TrackState& ts, const SynthSound* synth, const Sample* wf)
{
    if (!synth) {
        ts.synthMode = 0;
        stopChannel(track);   // vtable +8
        return 0;
    }
    // A hybrid's sample without data counts as none.
    const Sample* hybrid = wf;
    if (hybrid && hybrid->length() == 0)
        hybrid = nullptr;

    const auto& volTable = synth->volTable;
    const auto& wfTable = synth->wfTable;
    const uint32_t numWaves = uint32_t(synth->waves.size());

    // ---- volume table ----
    int32_t vc = ts.volCounter--;
    if (vc <= 1) {
        ts.volCounter = ts.volSpeed;
        if (ts.volSlide) {
            ts.synthVol += ts.volSlide;
            if (ts.synthVol < 0)
                ts.synthVol = 0;
            else if (ts.synthVol > 64)
                ts.synthVol = 64;
        }

        // Envelope wave (F4 / F5): the volume follows the wave's high bytes.
        uint32_t env = uint32_t(ts.envelopeWave);
        if (env) {
            if (env == 1 && hybrid) {
                if (!synthErrorShown) {
                    synthErrorShown = 3;
                    postSynthError(281);
                }
            } else if (env <= numWaves) {
                const SynthWave& w = synth->waves[env - 1];
                int32_t s = int8_t(uint16_t(w.data[ts.envelopePos]) >> 8);
                ++ts.envelopePos;
                ts.synthVol = (s + 128) >> 2;
                if (ts.envelopePos >= 0x80) {
                    ts.envelopePos = 0;
                    if (!ts.envelopeLoop)
                        ts.envelopeWave = 0;
                }
            } else if (!synthErrorShown) {
                synthErrorShown = 2;
                postSynthError(280);
            }
        }

        int32_t wait = ts.volWait;
        if (!wait || (ts.volWait = wait - 1) == 0) {
            int count;
            for (count = 1; count < 128; ++count) {
                int32_t pos = ts.volTablePos++;
                int32_t arg = pos + 1;
                uint8_t c = tableByte(volTable, pos);
                if (c < 0x80) {
                    ts.synthVol = c;
                    break;
                }
                bool more = true;
                switch (c) {
                case SynthVolSpd:
                    ts.volTablePos = arg + 1;
                    ts.volSpeed = tableByte(volTable, arg);
                    break;
                case SynthVolWai:
                    ts.volTablePos = arg + 1;
                    ts.volWait = tableByte(volTable, arg);
                    more = false;
                    break;
                case SynthVolChd:
                    ts.volTablePos = arg + 1;
                    ts.volSlide = -int32_t(tableByte(volTable, arg));
                    break;
                case SynthVolChu:
                    ts.volTablePos = arg + 1;
                    ts.volSlide = tableByte(volTable, arg);
                    break;
                case SynthVolEn1:
                    ts.volTablePos = arg + 1;
                    ts.envelopeWave = tableByte(volTable, arg) + 1;
                    ts.envelopeLoop = false;
                    ts.envelopePos = 0;
                    break;
                case SynthVolEn2:
                    ts.volTablePos = arg + 1;
                    ts.envelopeWave = tableByte(volTable, arg) + 1;
                    ts.envelopeLoop = true;
                    ts.envelopePos = 0;
                    break;
                case SynthVolEst:
                    ts.envelopeWave = 0;
                    break;
                case SynthVolJws:
                    ts.wfWait = 0;
                    ts.volTablePos = arg + 1;
                    ts.wfTablePos = tableByte(volTable, arg);
                    break;
                case SynthVolHlt:
                case SynthVolEnd:
                    ts.volTablePos = pos;   // stays on the halt
                    more = false;
                    break;
                case SynthVolJmp:
                    ts.volTablePos = tableByte(volTable, arg);
                    break;
                default:
                    more = false;
                    break;
                }
                if (!more)
                    break;
            }
            if (count == 128 && !synthErrorShown) {
                synthErrorShown = 2;
                postSynthError(279);
            }
        }
    }
    ts.synthVolume = uint8_t(((ts.synthVol * int32_t(ts.volume)) >> 6) + 1);

    // ---- waveform table ----
    int32_t wc = ts.wfCounter--;
    if (wc <= 1) {
        ts.wfCounter = ts.wfSpeed;
        if (ts.pitchSlide)
            ts.synthPitchOffset += ts.pitchSlide;

        int32_t wait = ts.wfWait;
        if (!wait || (ts.wfWait = wait - 1, wait == 1)) {
            int count;
            for (count = 1; count < 128; ++count) {
                int32_t pos = ts.wfTablePos++;
                int32_t arg = pos + 1;
                uint8_t c = tableByte(wfTable, pos);
                if (c < 0x80) {
                    // A waveform number: stream it on the track's channel.
                    if (c >= numWaves) {
                        if (!synthErrorShown) {
                            synthErrorShown = 2;
                            postSynthError(280);
                        }
                    } else {
                        const SynthWave& w = synth->waves[c];
                        // The mixer reads the waveform in place (MED passed the
                        // SynthSound's own buffer).
                        setStreamBuffer(track, const_cast<int16_t*>(w.data.data()), w.length);
                    }
                    break;
                }
                bool more = true;
                switch (c) {
                case SynthWfSpd:
                    ts.wfTablePos = arg + 1;
                    ts.wfSpeed = tableByte(wfTable, arg);
                    break;
                case SynthWfWai:
                    ts.wfTablePos = arg + 1;
                    ts.wfWait = tableByte(wfTable, arg);
                    more = false;
                    break;
                case SynthWfChd:
                    ts.wfTablePos = arg + 1;
                    ts.pitchSlide = tableByte(wfTable, arg);
                    break;
                case SynthWfChu:
                    ts.wfTablePos = arg + 1;
                    ts.pitchSlide = -int32_t(tableByte(wfTable, arg));
                    break;
                case SynthWfVbd:
                    ts.wfTablePos = arg + 1;
                    ts.synthVibDepth = tableByte(wfTable, arg);
                    break;
                case SynthWfVbs:
                    ts.wfTablePos = arg + 1;
                    ts.synthVibSpeed = tableByte(wfTable, arg);
                    break;
                case SynthWfRes:
                    ts.synthPitchOffset = 0;
                    break;
                case SynthWfVwf:
                    ts.wfTablePos = arg + 1;
                    ts.synthVibWave = tableByte(wfTable, arg) + 1;
                    break;
                case SynthWfJvs:
                    ts.wfTablePos = arg + 1;
                    ts.volTablePos = tableByte(wfTable, arg);
                    ts.volWait = 0;
                    break;
                case SynthWfHlt:
                case SynthWfEnd:
                    ts.wfTablePos = pos;
                    more = false;
                    break;
                case SynthWfArp: {
                    // The arpeggio is the run of values after FC; the table
                    // continues after it.
                    int32_t p = arg;
                    ts.synthArpStart = p;
                    ts.synthArpPos = p;
                    while (tableByte(wfTable, p) < 0x80)
                        ts.wfTablePos = ++p;
                    break;
                }
                case SynthWfJmp:
                    ts.wfTablePos = tableByte(wfTable, arg);
                    break;
                default:
                    more = false;
                    break;
                }
                if (!more)
                    break;
            }
            if (count == 128 && !synthErrorShown) {
                synthErrorShown = 2;
                postSynthError(279);
            }
        }
    }

    // ---- arpeggio: the note's frequency from the finetune's row ----
    int32_t freq = ts.frequency;
    int32_t arp = ts.synthArpPos;
    if (arp) {
        uint8_t note = uint8_t(ts.synthArpBase + tableByte(wfTable, arp));
        // Player+9404 + 144 * fineTune is noteFreq[fineTune + 8]; notes
        // above 0x47 take the row's last entry.
        const auto& row = noteFreq[size_t(ts.fineTune + 8)];
        freq = note <= 0x47 ? row[note] : row[71];
        ts.synthArpPos = arp + 1;
        if (tableByte(wfTable, arp + 1) >= 0x80)
            ts.synthArpPos = ts.synthArpStart;
    }

    // ---- vibrato ----
    int32_t pitch = ts.synthPitchOffset;
    if (ts.synthVibDepth) {
        uint32_t vw = uint32_t(ts.synthVibWave);
        if (vw == 1 && hybrid) {
            if (!synthErrorShown) {
                synthErrorShown = 3;
                postSynthError(281);
            }
        } else if (vw > numWaves) {
            if (!synthErrorShown) {
                synthErrorShown = 2;
                postSynthError(280);
            }
        } else {
            const int16_t* wave = vw ? synth->waves[vw - 1].data.data() : g_synthVibratoWave.data();
            pitch += (ts.synthVibDepth * wave[(uint32_t(ts.synthVibPhase) >> 4) & 0x1F]) >> 16;
            ts.synthVibPhase += ts.synthVibSpeed;
        }
    }

    // In period space (3579545 / Hz, the Amiga clock), 113 the shortest period.
    if (pitch && freq) {
        int32_t period = pitch + 3579545 / freq;
        if (period < 113)
            period = 113;
        return 3579545 / period;
    }
    return freq;
}

} // namespace med
