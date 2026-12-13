// A synthetic (or hybrid) sound: MED's SynthSound, 300 bytes in MED.exe,
// Instrument::synth when Instrument::type is InstrumentType::Synth.
//
// Two 128-byte programs drive it: the volume table and the waveform table
// (bytes < 0x80 are values, 0xF0..0xFF are commands: 0xFE JMP, 0xFA JWS/JVS
// cross-table jump, ...; see the synth player in core.synth). Waveforms are
// up to 64 records of 128 8-bit-precision samples. In a hybrid sound wave 0
// is the instrument's sample and is not editable.
//
// Declared by core.song, implemented by core.synth (libmed/src/Core/).
// The waveform helpers (copyWaveform, swap, synthWaveStretch 0x4A3890) are
// in med/Waveform.h.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace med {

// 260 bytes in MED.exe: {int32 length; int16 data[128]} (the player's Waveform).
struct SynthWave {
    int32_t length = 0;
    std::array<int16_t, 128> data{};

    // 0x4A30F0
    static int maxLength() { return 128; }
    // 0x4A3100: memmove of src.data[from, to) to data[dstPos].
    void copyRange(int dstPos, const SynthWave& src, int from, int to);
};

class SynthSound {
public:
    static constexpr int MaxWaves = 64;
    static constexpr int TableLength = 128;

    std::vector<SynthWave> waves;          // +0  (vector; first/last at +12/+16)
    int32_t volTableLen = 0;               // +24
    int32_t wfTableLen = 0;                // +28
    int32_t volSpeed = 0;                  // +32
    int32_t wfSpeed = 0;                   // +36
    std::array<uint8_t, TableLength> volTable{};  // +40
    std::array<uint8_t, TableLength> wfTable{};   // +168 (MED's copy ctor copies 132 bytes: +168..+299, i.e. currentWave too)
    int32_t currentWave = 0;               // +296 (editor's current wave)

    // 0x43E870: empty waves vector (rest zero).
    SynthSound() = default;
    // 0x43E500: waves, +24..+36, both tables, currentWave.
    SynthSound(const SynthSound&) = default;
    SynthSound& operator=(const SynthSound&) = default;

    // Accessors (core.synth). 0x433790 / 0x4337A0 (volTableLen() / wfTableLen())
    // are the members; 0x463120 get0 (returns the vector's first dword) is not ported.
    int getVolSpeed() const { return volSpeed; }                 // 0x463160
    int getWaveSpeed() const { return wfSpeed; }                 // 0x463170
    void setVolSpeed(int v) { volSpeed = v; }                    // 0x463180
    void setWaveSpeed(int v) { wfSpeed = v; }                    // 0x463190
    int getVolTableLen() const { return volTableLen; }           // 0x4631A0
    int getWaveTableLen() const { return wfTableLen; }           // 0x4631B0
    void setVolTableLen(int v) { volTableLen = v; }              // 0x4631C0
    void setWaveTableLen(int v) { wfTableLen = v; }              // 0x4631D0
    uint8_t* getVolTable() { return volTable.data(); }           // 0x4631E0
    uint8_t* getWaveTable() { return wfTable.data(); }           // 0x4631F0
    void setVolTableEntry(int i, uint8_t v) { volTable[size_t(i)] = v; }   // 0x463130
    void setWaveTableEntry(int i, uint8_t v) { wfTable[size_t(i)] = v; }   // 0x463140
    int currentWaveIndex() const { return currentWave; }         // 0x4A3160
    void setCurrentWaveIndex(int i) { currentWave = i; }         // 0x4A3170

    // 0x4A4CF0 (symbols: currentWave): &waves[currentWave], null when out of range.
    SynthWave* getCurrentWave();
    // 0x434A20: debugTrace of speeds, current wave and both tables.
    void dump() const;
};

} // namespace med
