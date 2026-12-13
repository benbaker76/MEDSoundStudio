// Conversion of the mixer's int32 output to device sample formats. MED's
// AudioDevice::fillBuffer (0x431DE0) used mix32ToInt16 / mix32ToUInt8 for
// DirectSound; AudioDevice::asioRender (0x432570) converted to float for
// ASIO. The device code is the app's now; these stay so every output (SDL3
// stream, render to file, medcli) converts exactly as MED did.
#pragma once

#include <cstdint>

namespace med {

// 0x430A00: int32 -> int16. clip != 0 saturates to [-32768, 32767];
// clip == 0 keeps the low 16 bits (wraps), as MED did with clipping off.
// count is in samples (frames * channels).
void mix32ToInt16(const int32_t* src, int16_t* dst, int count, int clip);

// 0x430AE0: int32 -> unsigned 8-bit (high byte of the low word ^ 0x80).
// clipMode 1 saturates (0xFF / 0x00); 0 wraps; any other value writes
// nothing (MED's behaviour, ported as is).
void mix32ToUInt8(const int32_t* src, uint8_t* dst, int count, int clipMode);

// The conversion inside AudioDevice::asioRender (0x432570), as a function:
// each int32 sample * (1/32768) as float, clamped to [-1, 1]; the output is
// always interleaved stereo (a mono source is duplicated to both channels).
// frames is the number of output frames (dst holds 2 * frames floats).
void mix32ToFloat(const int32_t* src, float* dst, int frames, bool stereoSrc);

} // namespace med
