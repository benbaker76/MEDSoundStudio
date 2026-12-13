// HighLife's sample loading: hlf_Zone::loadWave / wav_load / mp3_load and
// the sbFileName helpers. Upstream's versions are missing from
// third_party/highlife (HighLifeZone/Sample.cpp, sbFileName.cpp) or decode
// through mpglib (HighLifeMp3.cpp, not built), so these are ports of
// MED.exe's own HighLife build, onto the 2009 model (the wave properties in
// hlf_Wave, see HighLifeCompat.h for MED's inline layout):
//
//   loadWave 0x41B330, wav_load 0x41E750 (RIFF reader CWaveFile 0x409BF0..
//   0x409EA0), mp3_load 0x412FC0 (mpglib -> med::Mp3Decoder / minimp3).
//   .raw (anything not .wav / .mp3) goes to upstream's raw_load
//   (HighLifeRaw.cpp), the same code as MED's 0x4176F0.
//
// MED had no .ogg loader (its loadWave only knows wav and mp3; the rest is
// raw), so there is none here either.
#include "HighLifeDefines.h"
#include "HighLifeVoice.h"

#include "med/Mp3Decoder.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> readFile(const char* path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return {};
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

bool fileExists(const char* path)
{
    std::ifstream f(path, std::ios::binary);
    return bool(f);
}

uint32_t rd32(const uint8_t* p)
{
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

uint16_t rd16(const uint8_t* p)
{
    return uint16_t(p[0] | (p[1] << 8));
}

// MED's CWaveFile (0x409BF0..0x409EA0, the same reader as upstream's
// CDDSPRiffWave): walks the chunks from the file start, taking "fmt ",
// "data", "smpl" (and its first loop) and "inst"; any other id, RIFF's
// size word included, is skipped by its size word. No pad-byte handling.
struct RiffWave {
    uint16_t formatTag = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    std::vector<uint8_t> data;
    bool hasSmpl = false;
    bool hasInst = false;
    int32_t unityNote = 0;
    int32_t numLoops = 0;
    int32_t loopStart = 0;
    int32_t loopEnd = 0;
    uint8_t instNote = 0;
    int8_t instFine = 0;
    int8_t instGain = 0;
    uint8_t instLowNote = 0, instHighNote = 0, instLowVel = 0, instHighVel = 0;

    bool read(const std::vector<uint8_t>& f)
    {
        size_t pos = 0;
        const size_t n = f.size();
        auto avail = [&](size_t want) { return pos + want <= n; };
        while (avail(4)) {
            const uint32_t id = rd32(&f[pos]);
            pos += 4;
            if (id == 0x45564157u)   // "WAVE": no size word
                continue;
            if (!avail(4))
                break;
            const uint32_t size = rd32(&f[pos]);
            pos += 4;
            if (id == 0x46464952u) { // "RIFF": its size, then the chunks
                continue;
            } else if (id == 0x20746D66u) { // "fmt "
                if (avail(16)) {
                    formatTag = rd16(&f[pos]);
                    channels = rd16(&f[pos + 2]);
                    sampleRate = rd32(&f[pos + 4]);
                    bitsPerSample = rd16(&f[pos + 14]);
                }
                pos += size;
            } else if (id == 0x61746164u) { // "data"
                const size_t len = std::min<size_t>(size, n - pos);
                data.assign(f.begin() + std::ptrdiff_t(pos), f.begin() + std::ptrdiff_t(pos + len));
                pos += size;
            } else if (id == 0x6C706D73u) { // "smpl"
                hasSmpl = true;
                if (avail(36)) {
                    unityNote = int32_t(rd32(&f[pos + 12]));
                    numLoops = int32_t(rd32(&f[pos + 28]));
                    const uint32_t samplerData = rd32(&f[pos + 32]);
                    size_t p = pos + 36;
                    if (numLoops > 0 && p + 24 <= n) {
                        loopStart = int32_t(rd32(&f[p + 8]));
                        loopEnd = int32_t(rd32(&f[p + 12]));
                    }
                    pos = p + size_t(std::max(numLoops, 0)) * 24 + samplerData;
                } else {
                    pos += size;
                }
            } else if (id == 0x74736E69u) { // "inst"
                hasInst = true;
                if (avail(7)) {
                    instNote = f[pos];
                    instFine = int8_t(f[pos + 1]);
                    instGain = int8_t(f[pos + 2]);
                    instLowNote = f[pos + 3];
                    instHighNote = f[pos + 4];
                    instLowVel = f[pos + 5];
                    instHighVel = f[pos + 6];
                }
                pos += size;
            } else {
                pos += size;
            }
        }
        return true;
    }
};

} // namespace

// ---------------------------------------------------------------------------
// sbFileName

void sbFileName::getName(const char* path, char* out, int maxLen)
{
    if (!out || maxLen <= 0)
        return;
    const char* name = path ? path : "";
    for (const char* p = name; *p; ++p) {
        if (*p == '/' || *p == '\\' || *p == ':')
            name = p + 1;
    }
    std::strncpy(out, name, size_t(maxLen));
    out[maxLen] = 0;
}

void sbFileName::getTitle(const char* path, char* out, int maxLen)
{
    getName(path, out, maxLen);
    if (char* dot = std::strrchr(out, '.'))
        *dot = 0;
}

// ---------------------------------------------------------------------------
// hlf_Zone loaders

// 0x41B330: the zone's name is the file's title (MED: GetFileTitle, then the
// last four characters cut, taken to be ".ext"), the wave's path the file
// name; the loader by the lower-cased file name's last three letters; then
// the length in ticks (hlf_Wave::setNumTicks). Returns 0 when nothing could
// be read (MED went on regardless).
int hlf_Zone::loadWave(HWND const hwnd, char* pfilename)
{
    if (!pfilename || !fileExists(pfilename))
        return 0;

    char title[_MAX_PATH];
    sbFileName::getName(pfilename, title, _MAX_PATH - 1);
    const size_t len = std::strlen(title);
    if (len >= 4)
        title[len - 4] = 0;
    std::memcpy(name, title, sizeof title);

    std::string lower(pfilename);
    for (char& ch : lower)
        ch = char(std::tolower(static_cast<unsigned char>(ch)));
    const std::string ext = lower.size() >= 3 ? lower.substr(lower.size() - 3) : lower;

    int ok;
    if (ext == "wav")
        ok = wav_load(hwnd, pfilename);
    else if (ext == "mp3")
        ok = mp3_load(hwnd, pfilename);
    else
        ok = raw_load(hwnd, pfilename);
    if (!ok)
        return 0;

    std::strncpy(pWave->path, pfilename, _MAX_PATH - 1);
    pWave->path[_MAX_PATH - 1] = 0;
    pWave->setNumTicks();
    return 1;
}

// 0x41E750. 8-bit unsigned, 16 / 24-bit signed and 32-bit float data; other
// widths load as silence. The loop end is the length unless the "smpl" chunk
// has a loop (then forward loop, end + 1); "smpl" gives the root key, "inst"
// the key / velocity range, root key, fine tune and gain.
int hlf_Zone::wav_load(HWND const hwnd, char* pfilename)
{
    RiffWave wav;
    const std::vector<uint8_t> file = readFile(pfilename);
    if (file.empty() || !wav.read(file))
        return 0;
    if (wav.data.empty()) {
        MessageBox(hwnd, "File Error. Unsupported Wave Chunk(s)", "discoDSP HighLife", MB_OK | MB_ICONERROR);
        return 0;
    }
    const int bits = wav.bitsPerSample;
    const int frameBytes = bits / 8 * wav.channels;
    if (frameBytes <= 0)
        return 0;   // MED divided by zero here
    const int frames = int(wav.data.size() / size_t(frameBytes));
    allocWave(wav.channels, frames);

    pWave->sample_rate = int(wav.sampleRate);
    pWave->loop_end = pWave->num_samples;
    if (wav.hasSmpl) {
        if (wav.numLoops >= 1) {
            pWave->loop_mode = 1;
            pWave->loop_start = wav.loopStart;
            pWave->loop_end = wav.loopEnd + 1;
        }
        midi_root_key = wav.unityNote;
    }
    if (wav.hasInst) {
        lo_input_range.midi_key = wav.instLowNote;
        hi_input_range.midi_key = wav.instHighNote;
        lo_input_range.midi_vel = wav.instLowVel;
        hi_input_range.midi_vel = wav.instHighVel;
        midi_root_key = wav.instNote;
        midi_fine_tune = wav.instFine;
        mp_gain = wav.instGain;
    }

    // Interleaved: sample index i = frame * channels + channel.
    const uint8_t* d = wav.data.data();
    const int channels = pWave->num_channels;
    int i = 0;
    for (int s = 0; s < frames; ++s) {
        for (int c = 0; c < channels; ++c, ++i) {
            float v;
            switch (bits) {
            case 8:
                v = float((double(d[i]) - 128.0) * 0.0078125);
                break;
            case 16:
                v = float(double(int16_t(rd16(d + 2 * i))) * 0.000030517578);
                break;
            case 24: {
                const uint8_t* p = d + 3 * i;
                const int32_t x = int32_t(p[0]) + (int32_t(p[1]) + int32_t(int8_t(p[2])) * 256) * 256;
                v = float(double(x) * 0.0000001192092895507812);
                break;
            }
            case 32: {
                float f;
                std::memcpy(&f, d + 4 * i, 4);
                v = f;
                break;
            }
            default:
                continue;
            }
            pWave->data[c]->pBuf[WAVE_PAD + s] = v;
        }
    }
    return 1;
}

// 0x412FC0: skips to the first byte 0xFF followed by a byte with high nibble
// 0xF, decodes the rest to 16-bit PCM and scales it by 1/32768. MED always
// took the PCM as two interleaved channels (its test "fr.stereo < 3" is true
// for mono streams too), so a mono MP3 loads as a two-channel sample of half
// the length, alternate samples left and right: kept. The sample rate is not
// read (the wave keeps its 44100 default).
int hlf_Zone::mp3_load(HWND const hwnd, char* pfilename)
{
    const std::vector<uint8_t> file = readFile(pfilename);
    if (file.empty()) {
        char msg[_MAX_PATH + 64];
        std::snprintf(msg, sizeof msg, "File \"%s\" not available for reading", pfilename);
        MessageBox(hwnd, msg, "discoDSP HighLife", MB_OK | MB_ICONERROR);
        return 0;
    }
    // MED looped forever when there was no sync.
    size_t sync = 0;
    bool found = false;
    for (size_t i = 0; i + 1 < file.size(); ++i) {
        if (file[i] == 0xFF && (file[i + 1] >> 4) == 0xF) {
            sync = i;
            found = true;
            break;
        }
    }
    if (!found)
        return 0;

    med::Mp3Decoder::Pcm pcm;
    if (!med::Mp3Decoder::decode(file.data() + sync, file.size() - sync, pcm))
        return 0;

    const int channels = 2;
    const int samples = int(pcm.samples.size() / size_t(channels));
    allocWave(channels, samples);
    for (int s = 0; s < samples; ++s) {
        for (int c = 0; c < channels; ++c)
            pWave->data[c]->pBuf[s + WAVE_PAD] = float(double(pcm.samples[size_t(s * channels + c)]) * 0.000030517578);
    }
    return 1;
}
