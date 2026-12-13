// MP3 decoding: an adapter over minimp3 (third_party) in place of the
// mpglib MED.exe linked (InitMP3 0x41EF40, decodeMP3 0x41F140, ExitMP3
// 0x41EFA0, layer II/III at 0x42B310..0x42EC10, make_decode_tables
// 0x4C2A30). MED's only user is the HighLife sampler's .mp3 import
// (CHighLife::loadMp3 0x41B330, see med/HighLife.h): it skipped to the first
// frame sync (0xFF then a byte whose high nibble is 0xF), decoded the whole
// stream to 16-bit PCM in 0x4000-byte input blocks (a temp file
// "highlifetemp.raw" in between) and scaled samples by 1/32768 to float.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace med {

class Mp3Decoder {
public:
    struct Pcm {
        int channels = 0;              // 1 or 2 (from the first frame)
        int sampleRate = 0;            // Hz (from the first frame)
        std::vector<int16_t> samples;  // interleaved, frames * channels
        size_t frames() const { return channels ? samples.size() / size_t(channels) : 0; }
    };

    // Decodes a whole MP3 stream (leading garbage / ID3 skipped up to the
    // first frame sync, as MED did). False when no frame decodes.
    static bool decode(const uint8_t* data, size_t size, Pcm& out);
    static bool decodeFile(const std::string& path, Pcm& out);
};

} // namespace med
