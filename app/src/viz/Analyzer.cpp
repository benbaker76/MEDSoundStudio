#include "viz/Analyzer.h"

#include <med/AppState.h>
#include <med/Player.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

namespace viz {

namespace {

constexpr int RingSize = 1 << 13;   // mono samples kept from the output
constexpr int FftSize = 2048;
constexpr float SpecDecay = 0.12f;  // VT3's per-frame fall
constexpr float VuDecay = 0.06f;

std::array<float, RingSize> g_ring{};
std::atomic<uint32_t> g_write{0};
std::atomic<int> g_rate{44100};

std::array<float, SpecBands> g_spec{};
std::array<float, 64> g_vu{};

// Radix-2 in place.
void Fft(std::vector<std::complex<float>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * 3.14159265358979f / float(len);
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t k = 0; k < len / 2; k++) {
                const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

} // namespace

void Feed(const float* stereo, int frames, int sampleRate)
{
    uint32_t w = g_write.load(std::memory_order_relaxed);
    for (int i = 0; i < frames; i++)
        g_ring[(w + uint32_t(i)) & (RingSize - 1)] = 0.5f * (stereo[2 * i] + stereo[2 * i + 1]);
    g_write.store(w + uint32_t(frames), std::memory_order_release);
    g_rate.store(sampleRate, std::memory_order_relaxed);
}

// frames since the song played or a channel sounded
static int g_quietFrames = 1000;
constexpr int QuietTail = 20;   // a third of a second at 60 frames: the wave dies away

void Update(bool playing)
{
    for (float& s : g_spec)
        s = std::max(0.0f, s - SpecDecay);
    for (float& v : g_vu)
        v = std::max(0.0f, v - VuDecay);
    med::Player* p = med::app().player.get();
    bool sounded = playing;
    if (p)
        for (const auto& peak : p->channelPeak)
            sounded = sounded || peak.load(std::memory_order_relaxed) > 0;
    g_quietFrames = sounded ? 0 : std::min(g_quietFrames + 1, 1000);
    // the levels follow whatever sounds: the song, or notes played from the
    // keyboard while it is stopped (as other trackers' meters do)
    if (!p || !Sounding()) {
        if (p)
            for (auto& peak : p->channelPeak)
                peak.store(0.0f, std::memory_order_relaxed);
        return;
    }
    // VU: the mixer's peaks since the last frame
    for (size_t c = 0; c < g_vu.size(); c++) {
        const float peak = p->channelPeak[c].exchange(0.0f, std::memory_order_relaxed);
        // a little lift for the quiet end, as a meter reads
        const float level = peak > 0 ? std::sqrt(peak) : 0.0f;
        g_vu[c] = std::max(g_vu[c], level);
    }
    // Spectrum: the last FftSize samples, Hann window, 42 bands spaced
    // logarithmically from 40 Hz to 16 kHz, -60..0 dB as 0..1.
    static std::vector<std::complex<float>> buf(FftSize);
    const uint32_t end = g_write.load(std::memory_order_acquire);
    for (int i = 0; i < FftSize; i++) {
        const float hann = 0.5f - 0.5f * std::cos(2.0f * 3.14159265f * float(i) / float(FftSize - 1));
        buf[size_t(i)] = {g_ring[(end - FftSize + uint32_t(i)) & (RingSize - 1)] * hann, 0.0f};
    }
    Fft(buf);
    const float rate = float(g_rate.load(std::memory_order_relaxed));
    const float lo = 40.0f, hi = std::min(16000.0f, rate * 0.5f);
    for (int b = 0; b < SpecBands; b++) {
        const float f0 = lo * std::pow(hi / lo, float(b) / SpecBands);
        const float f1 = lo * std::pow(hi / lo, float(b + 1) / SpecBands);
        int k0 = int(f0 * FftSize / rate), k1 = std::max(k0 + 1, int(f1 * FftSize / rate));
        k1 = std::min(k1, FftSize / 2);
        float mag = 0;
        for (int k = k0; k < k1; k++)
            mag = std::max(mag, std::abs(buf[size_t(k)]));
        // full-scale sine through a Hann window: FftSize / 4
        const float db = 20.0f * std::log10(std::max(1e-9f, mag / (FftSize / 4.0f)));
        const float level = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        g_spec[size_t(b)] = std::max(g_spec[size_t(b)], level);
    }
}

const std::array<float, SpecBands>& Spectrum() { return g_spec; }
const std::array<float, 64>& Vu() { return g_vu; }

bool Sounding()
{
    return g_quietFrames < QuietTail;
}

bool Moving()
{
    return std::any_of(g_spec.begin(), g_spec.end(), [](float v) { return v > 0; }) ||
           std::any_of(g_vu.begin(), g_vu.end(), [](float v) { return v > 0; });
}

} // namespace viz
