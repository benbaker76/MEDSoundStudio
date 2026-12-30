// Record Song As Sample, to disk: the device-independent half of MED's
// RecSampleDlg::recordToDisk (0x4911C0). The song is played offline
// (Player::play(..., offline = true)) and rendered by calling
// Player::fillBuffer (vtable +4) 0x4000 bytes at a time; every block is
// converted (mix32ToInt16 / mix32ToUInt8, saturating), byte-swapped or
// sign-flipped for the format, and written; the header sizes are patched
// at the end. This is also the golden-check renderer (medcli).
//
// The dialog half (file chooser, enabling controls 1307..1312, the
// byte / second counters 1309 / 1310, pumping messages and the pacing
// Sleep of cfg 2301) stays in the app (ui.dialogs, RecSampleDlg); it calls
// this with a progress callback.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>

namespace med {

class Player;
class Song;

// cfg 2300.
enum class RecordFormat : int32_t {
    Wav = 0,    // RIFF, 44-byte header (static template aRiff), little-endian
    Aiff = 1,   // FORM AIFF, 54-byte header (aForm), 80-bit IEEE rate, big-endian, signed 8-bit
    Maud = 2,   // FORM MAUD, 60-byte header (aForm_0), big-endian
    Raw = 3,    // headerless; 16-bit is big-endian and starts with the 8-byte tag "Raw16Bit"
};

struct RecordSettings {
    RecordFormat format = RecordFormat::Wav;   // cfg 2300
    int32_t bits = 16;                         // cfg 1505: 0 -> 8, else 16
    int32_t mixRate = 44100;                   // Config::getMixRateHz (cfg 1504)
    bool fromCursor = false;                   // MED: !(arg fromStart)
    int32_t playMode = 0;                      // Player::play's fromCursor argument (MED passes it through)
};

struct RecordProgress {
    uint32_t bytesWritten = 0;   // g_recBytesWritten (0xDC8730), header included
    int32_t seconds = 0;         // g_recSeconds (0xDC8738)
};

// The same, a block at a time, for a caller that cannot block or start a
// thread (the web build). Opens the file and starts the song; step() renders
// and writes one block, false once the song has ended; finish() stops the
// player and completes the header (call it after a stop too). All throw
// OM_Error_File on a write error; the destructor stops the player.
class SongRecording {
public:
    SongRecording(Player& player, Song& song, const std::filesystem::path& path, const RecordSettings& settings);
    ~SongRecording();
    bool step();
    void finish();
    const RecordProgress& progress() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

// Renders `song` (its current sub-song; stereo from SubSong flag 0x04) to
// `path`. `progress` is called after every block; returning false stops
// (g_recStopRequested 0xDC8734). Stops at the song end (Player::playing
// cleared). Returns false if there is nothing to record; write errors
// throw OM_Error_File (from MFile, as in MED).
// 0x4911C0
bool recordSongToDisk(Player& player, Song& song, const std::filesystem::path& path,
                      const RecordSettings& settings,
                      const std::function<bool(const RecordProgress&)>& progress = {});

// writeIeeeExtended (0x490C40) belongs to io.formats.

} // namespace med
