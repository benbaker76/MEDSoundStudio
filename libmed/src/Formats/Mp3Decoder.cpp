// MP3 decoding through minimp3 (third_party/minimp3, CC0), in place of the
// mpglib MED.exe linked. As MED's HighLife import (CHighLife::loadMp3
// 0x41B330): skip to the first frame sync (0xFF, then a byte whose high
// nibble is 0xF), decode every frame to 16-bit PCM, and take the channel
// count and rate from the first decoded frame. MED wrote each frame's PCM
// to a temp file as mpglib produced it and read the file back with the
// first frame's format, so frames are appended as they come here too.
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

#include "med/Mp3Decoder.h"

#include <fstream>
#include <iterator>

namespace med {

bool Mp3Decoder::decode(const uint8_t* data, size_t size, Pcm& out)
{
    out = Pcm{};
    size_t pos = 0;
    while (pos + 1 < size && !(data[pos] == 0xFF && (data[pos + 1] & 0xF0) == 0xF0))
        ++pos;
    if (pos + 1 >= size)
        return false;

    mp3dec_t dec;
    mp3dec_init(&dec);
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    while (pos < size) {
        mp3dec_frame_info_t info{};
        const int remaining = size - pos > size_t(INT32_MAX) ? INT32_MAX : int(size - pos);
        const int samples = mp3dec_decode_frame(&dec, data + pos, remaining, pcm, &info);
        if (info.frame_bytes == 0)
            break;   // no further frame in the rest of the stream
        pos += size_t(info.frame_bytes);
        if (samples == 0)
            continue;   // a skipped (non-audio or damaged) frame
        if (out.channels == 0) {
            out.channels = info.channels;
            out.sampleRate = info.hz;
        }
        out.samples.insert(out.samples.end(), pcm, pcm + size_t(samples) * size_t(info.channels));
    }
    return out.channels != 0;
}

bool Mp3Decoder::decodeFile(const std::string& path, Pcm& out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        out = Pcm{};
        return false;
    }
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return decode(bytes.data(), bytes.size(), out);
}

} // namespace med
