// Stub: the MP3 decoder MED.exe linked (mpglib) is to be replaced by
// minimp3 (docs/PORTING.md), which is not in the tree yet. Until it is,
// decoding reports "no frame decoded".
#include "med/Mp3Decoder.h"

namespace med {

bool Mp3Decoder::decode(const uint8_t* data, size_t size, Pcm& out)
{
    (void)data;
    (void)size;
    out = Pcm{};
    return false;
}

bool Mp3Decoder::decodeFile(const std::string& path, Pcm& out)
{
    (void)path;
    out = Pcm{};
    return false;
}

} // namespace med
