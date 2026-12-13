// Standard MIDI File export of one sub-song (0x49C740..0x49C910): SMF
// format 0, one MTrk. Walks the section list / playing sequences / blocks
// as the player does, writes notes on each instrument's MIDI channel and
// preset, and maps MED commands to MIDI (0x0F tempo -> FF 51, 0x0C volume,
// pitch bend, controllers ...). MED kept the writer's state in globals
// (0xDC8884..0xDC8890); they stay static here for the port-first pass.
#pragma once

#include <cstdint>
#include <fstream>
#include <string>

namespace med {

class Song;
class SubSong;

// MED threw a bare one-byte object of this type (RTTI ".?AVMidiWriteError@@")
// on any fwrite failure or when the file is not open.
struct MidiWriteError {};

class SmfWriter {
public:
    // 0x49C910
    static void saveSubSong(const std::string& path, Song& song, SubSong& ss);

private:
    // 0x49C740: throws MidiWriteError.
    static void writeBE32(uint32_t value);
    // 0x49C7A0: MIDI variable-length quantity; byteCounter += its length.
    static void writeVarLen(uint32_t value, int32_t& byteCounter);
    // 0x49C800: delta (curTick - lastEventTick) then the event bytes;
    // trackBytes += both, lastEventTick = curTick.
    static void writeEvent(const uint8_t* data, uint16_t len);
    // 0x49C870: FF 51 03, 60000000 / bpm (unsigned division) us per quarter.
    static void writeTempo(unsigned bpm);

    static inline std::ofstream* outFile = nullptr;   // g_smfOutFile 0xDC8888 (FILE*)
    static inline int32_t lastEventTick = 0;          // g_smfLastEventTick 0xDC8884
    static inline int32_t trackBytes = 0;             // g_smfTrackBytes 0xDC888C
    static inline int32_t curTick = 0;                // g_smfCurTick 0xDC8890
    // g_smfHeaderMetaEvents 0xD57AFC: the prebuilt MThd / meta events
    // (time signature at 0xD57B04, division at 0xD57B18) live in the .cpp.
};

} // namespace med
