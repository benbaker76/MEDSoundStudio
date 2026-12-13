#include "med/ScanSongConvertToMixMode.h"

#include "med/Song.h"

namespace med {

namespace {
// byte_D53D00: the pans MED gives tracks 0..7 of a converted 4-channel song
// (Amiga LRRL LRRL).
constexpr int8_t g_defaultTrackPan8[8] = {-16, 16, 16, -16, -16, 16, 16, -16};
}

// 0x46BA20 (symbols: ScanSongConvertToMixMode::processNote)
void ScanSongConvertToMixMode::visitNote(NoteCell& note)
{
    uint8_t n = note.note;
    if (!n || n > 0x67)
        return;
    const int32_t i = currentInstr;
    // MED indexed its tables with the raw instrument byte; bytes above 63
    // read neighbouring members. The port stops at the tables' end.
    if (i < 0 || i >= int32_t(hasSample.size()))
        return;
    if (!hasSample[size_t(i)])
        return;
    if (isMidi[size_t(i)]) {
        if (shiftMidi)
            note.note = uint8_t(n + 24);
        return;
    }
    // Down by octaves while the transposed note is above 36 (and the note
    // is at least 12), then up two octaves into the mix-mode range.
    for (; n >= 12; note.note = n) {
        n = note.note;
        if (transpose[size_t(i)] + note.note <= 36)
            break;
        n = uint8_t(n - 12);
    }
    note.note = uint8_t(note.note + 24);
}

// 0x46BA90 (symbols: SubSong::setDefaultTrackVolumes)
void ScanSongConvertToMixMode::beginSubSong(SubSong& ss)
{
    ss.flags |= 4;
    for (int track = 0; track < 8; ++track)
        ss.setTrackPan(track, g_defaultTrackPan8[track]);
}

// 0x46C540
void ScanSongConvertToMixMode::run(Song& song, bool shift)
{
    shiftMidi = shift;
    hasSample[0] = true;
    transpose[0] = 0;
    for (unsigned i = 0; i < unsigned(MaxInstruments); ++i) {
        const Instrument* ins = song.instrument(i);
        const Sample* s = song.samples[i].get();
        hasSample[i + 1] = s && (ins->type != InstrumentType::Synth || s->length() != 0);
        transpose[i + 1] = ins->transpose;
        isMidi[i + 1] = ins->type == InstrumentType::Midi;
    }
    scan(song);
}

} // namespace med
