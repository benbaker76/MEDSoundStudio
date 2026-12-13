#include "med/ScanSongConvertTempo.h"

#include "med/Song.h"

namespace med {

// byte_B5E5BF. MED indexed it with the old tempo 1..10 without the -1, so
// entry 0 (64) is only reached by a sub-song tempo of 0 and entry 10 is the
// following byte, 0.
const uint8_t g_oldTempoTable[11] = {64, 179, 164, 152, 141, 131, 123, 116, 110, 104, 0};

// 0x46B9E0 (symbols: ScanSongConvertTempo::processCmd)
void ScanSongConvertTempo::visitCmd(CmdCell& cmd)
{
    if (cmd.cmd == 0x0F) {
        const uint8_t v = cmd.arg1;
        if (v && v <= 0xF0) {
            if (v <= 10)
                cmd.arg1 = g_oldTempoTable[v];
            else
                cmd.arg1 = 99;
        }
    }
}

// 0x46BBE0 (symbols: Instrument::convertOldDefaults)
void ScanSongConvertTempo::beginSubSong(SubSong& ss)
{
    ss.setBpmMode(1);
    ss.setLinesPerBeat(4);
    const uint16_t t = ss.tempo.tempo;
    if (t >= 10)
        ss.setTempo(99);
    else
        ss.setTempo(g_oldTempoTable[t]);
}

} // namespace med
