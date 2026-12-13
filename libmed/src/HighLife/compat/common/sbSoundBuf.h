// sbSoundBuf.h: a reconstruction (missing from third_party/highlife). The
// 2009 HighLife keeps each channel of a hlf_Wave in an sbSoundBuf; the engine
// only reads pBuf: numSamples + 2 * WAVE_PAD floats, the sample data starting
// at pBuf + WAVE_PAD (as MED's inline channel buffers, HLZone+2696, which
// held numSamples + 512 floats, 256 of zero padding each side).
#pragma once

class sbSoundBuf {
public:
    sbSoundBuf() = default;
    explicit sbSoundBuf(int numFloats) : pBuf(new float[numFloats]()), size(numFloats) {}
    ~sbSoundBuf() { delete[] pBuf; }
    sbSoundBuf(const sbSoundBuf&) = delete;
    sbSoundBuf& operator=(const sbSoundBuf&) = delete;

    float* pBuf = nullptr;
    int size = 0;   // floats in pBuf (padding included)
};
