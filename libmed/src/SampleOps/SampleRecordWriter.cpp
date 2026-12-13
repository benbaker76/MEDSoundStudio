// The device-independent half of sample recording: SampleEdWin::recordSample
// (0x49AAF0) set up the instance block, sampleRecordWaveInProc (0x496C50)
// copied each filled waveIn buffer into the work sample.
#include "med/SampleOps.h"

namespace med {

// 0x49AAF0 (instance block {target, bufferBytes, writePos, remaining,
// framesPerBuffer, event}): the buffers held 16-bit frames, interleaved
// when the sample is stereo; recording ran for the sample's length.
SampleRecordWriter::SampleRecordWriter(Sample& target, int32_t framesPerBuffer)
    : target_(&target),
      bufferBytes_(2 * ((target.numChannels() == 2) + 1) * framesPerBuffer),
      writePos_(0),
      remaining_(target.length()),
      framesPerBuffer_(framesPerBuffer)
{
}

// 0x496C50 sampleRecordWaveInProc, WIM_DATA (0x3C0). The SetEvent that woke
// recordSample's loop is the caller's.
void SampleRecordWriter::write(const int16_t* interleaved)
{
    Sample& s = *target_;
    int32_t end = writePos_ + framesPerBuffer_;
    if (end >= s.length())
        end = s.length();
    const int16_t* in = interleaved;
    if (s.numChannels() == 2) {
        for (int32_t pos = writePos_; pos < end; ++pos) {
            s.setSample(pos, 0, in[0]);
            s.setSample(pos, 1, in[1]);
            in += 2;
        }
    } else {
        for (int32_t pos = writePos_; pos < end; ++pos)
            s.setSample(pos, 0, *in++);
    }
    writePos_ += framesPerBuffer_;
    remaining_ = remaining_ - framesPerBuffer_ <= 0 ? 0 : remaining_ - framesPerBuffer_;
}

} // namespace med
