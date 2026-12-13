// recordSongToDisk: the rendering half of MED's RecSampleDlg::recordToDisk
// (0x4911C0). The dialog half (file chooser, controls 1307..1312, message
// pump, the pacing Sleep of cfg 2301) is the program's; the Armadillo
// registration gate (app_hasAltRegName) is dropped.
#include "med/SongRecorder.h"

#include "med/BinaryIO.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MixConvert.h"
#include "med/Player.h"
#include "med/Song.h"

#include <array>
#include <cstring>
#include <vector>

namespace med {

namespace {

// MED's header templates (static data, patched in place before each
// write): aRiff 0xD5554C (44 bytes), aForm 0xD55514 (AIFF, 54 bytes),
// aForm_0 0xD554D8 (MAUD, 60 bytes).
constexpr std::array<uint8_t, 44> kWavHeader = {
    'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
    0x10, 0, 0, 0, 0x01, 0, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x01, 0, 0x08, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0};
constexpr std::array<uint8_t, 54> kAiffHeader = {
    'F', 'O', 'R', 'M', 0, 0, 0, 0, 'A', 'I', 'F', 'F', 'C', 'O', 'M', 'M',
    0, 0, 0, 0x12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 'S', 'S', 'N', 'D', 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0};
constexpr std::array<uint8_t, 60> kMaudHeader = {
    'F', 'O', 'R', 'M', 0, 0, 0, 0, 'M', 'A', 'U', 'D', 'M', 'H', 'D', 'R',
    0, 0, 0, 0x20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 'M', 'D', 'A', 'T', 0, 0, 0, 0};

} // namespace

// 0x4911C0
bool recordSongToDisk(Player& player, Song& song, const std::filesystem::path& path,
                      const RecordSettings& settings,
                      const std::function<bool(const RecordProgress&)>& progress)
{
    if (!song.curSubSong)
        return false;

    std::vector<int32_t> mixBuf(0x1000);   // 0x4000 bytes of int32 samples
    std::vector<int16_t> out16(0x1000);
    std::vector<uint8_t> out8(0x1000);
    MFile f(path.string(), true, false, false);

    const int bits = (settings.bits == 0 || settings.bits == 8) ? 8 : 16;
    const uint32_t rate = uint32_t(settings.mixRate);
    const RecordFormat format = settings.format;
    const bool stereo = (song.curSubSong->flags & 4) != 0;
    // The time stamp handed to fillBuffer advances by one block's length in ms.
    const uint32_t msPerBlock = (stereo ? 2048000u : 4096000u) / rate;
    bool flipSign8 = false;   // AIFF: signed 8-bit
    bool swap16 = false;      // AIFF, MAUD, RAW: big-endian 16-bit
    RecordProgress prog;

    switch (format) {
    case RecordFormat::Wav: {
        auto h = kWavHeader;
        int blockAlign = 1;
        if (bits == 16) {
            h[34] = 16;
            blockAlign = 2;
        } else {
            h[34] = 8;
        }
        if (stereo) {
            h[22] = 2;
            blockAlign *= 2;
        } else {
            h[22] = 1;
        }
        h[32] = uint8_t(blockAlign);
        const uint32_t byteRate = rate * uint32_t(blockAlign);
        // MED stored the rate as a word and the byte rate's low three bytes.
        h[24] = uint8_t(rate);
        h[25] = uint8_t(rate >> 8);
        h[28] = uint8_t(byteRate);
        h[29] = uint8_t(byteRate >> 8);
        h[30] = uint8_t(byteRate >> 16);
        f.write(h.data(), int32_t(h.size()));
        prog.bytesWritten = 44;
        break;
    }
    case RecordFormat::Aiff: {
        auto h = kAiffHeader;
        h[21] = uint8_t(stereo + 1);
        h[27] = uint8_t(bits == 16 ? 16 : 8);
        writeIeeeExtended(int(rate), h.data() + 28);
        f.write(h.data(), int32_t(h.size()));
        flipSign8 = true;
        swap16 = true;
        prog.bytesWritten = 54;
        break;
    }
    case RecordFormat::Maud: {
        auto h = kMaudHeader;
        const uint8_t b = uint8_t(bits == 16 ? 16 : 8);
        h[27] = b;
        h[25] = b;
        if (stereo) {
            h[35] = 1;
            h[37] = 2;
        } else {
            h[35] = 0;
            h[37] = 1;
        }
        h[30] = uint8_t(rate >> 8);
        h[31] = uint8_t(rate);
        f.write(h.data(), int32_t(h.size()));
        swap16 = true;
        prog.bytesWritten = 60;
        break;
    }
    case RecordFormat::Raw:
        if (bits == 16) {
            f.writeBE32(0x52617731);   // "Raw1"
            f.writeBE32(0x36426974);   // "6Bit"
            prog.bytesWritten = 8;
            swap16 = true;
        } else {
            prog.bytesWritten = 0;
        }
        break;
    }

    // MED: play(song, playMode, fromStart == 0, startPlaying, offline).
    player.play(&song, settings.playMode != 0, settings.fromCursor, true, true);

    uint32_t frameBytes = bits == 16 ? 2 : 1;
    if (stereo)
        frameBytes *= 2;
    uint32_t dataBytes = 0;
    uint32_t timeMs = 0;
    bool stopRequested = false;
    do {
        player.fillBuffer(timeMs, mixBuf.data(), 0x4000);
        timeMs += msPerBlock;
        uint32_t n;
        if (bits == 16) {
            mix32ToInt16(mixBuf.data(), out16.data(), 4096, 1);
            if (swap16) {
                for (int16_t& s : out16)
                    s = int16_t(uint16_t((uint16_t(s) >> 8) | (uint16_t(s) << 8)));
            }
            f.write(out16.data(), 0x2000);
            n = 0x2000;
        } else {
            mix32ToUInt8(mixBuf.data(), out8.data(), 4096, 1);
            if (flipSign8) {
                for (uint8_t& b : out8)
                    b ^= 0x80;
            }
            f.write(out8.data(), 4096);
            n = 4096;
        }
        dataBytes += n;
        prog.bytesWritten += n;
        prog.seconds = int32_t(dataBytes / (rate * frameBytes));
        // MED refreshed the byte / second counters (1309 / 1310) here and
        // saw the stop button (g_recStopRequested) after pumping messages.
        if (progress && !progress(prog))
            stopRequested = true;
        if (!player.playing)
            break;
        if (player.playingSong)
            player.playingSong->curSubSong->setPosition(player.playPos);
        host().notify(MainMsg::RefreshPosition, 0, 0);
    } while (!stopRequested);
    player.stop();

    switch (format) {
    case RecordFormat::Wav:
        f.seek(40);
        f.writeLE32(dataBytes);
        f.seek(4);
        f.writeLE32(prog.bytesWritten - 8);
        break;
    case RecordFormat::Aiff:
        f.seek(42);
        f.writeBE32(dataBytes + 8);
        f.seek(22);
        // numSampleFrames: MED wrote 2 * bytes / frame size (twice the
        // frame count). Kept.
        f.writeBE32(2 * dataBytes / frameBytes);
        f.seek(4);
        f.writeBE32(prog.bytesWritten - 8);
        break;
    case RecordFormat::Maud:
        f.seek(56);
        f.writeBE32(dataBytes);
        f.seek(20);
        f.writeBE32(2 * dataBytes / frameBytes);   // same factor 2 as AIFF
        f.seek(4);
        f.writeBE32(prog.bytesWritten - 8);
        break;
    case RecordFormat::Raw:
        break;
    }
    return true;
}

} // namespace med
