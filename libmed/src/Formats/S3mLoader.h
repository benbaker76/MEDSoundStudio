// ScreamTracker 3 import (0x4845F0).
#pragma once

#include <cstdint>

namespace med {

class MFile;
class Song;

// S3M header, 0x60 bytes (little-endian on disk).
#pragma pack(push, 1)
struct S3Mheader {
    char title[28];              // +0  OEM charset (converted OemToChar -> ANSI)
    uint8_t marker1A;            // +28 0x1A
    uint8_t type;                // +29 16
    uint16_t unk30;              // +30
    uint16_t ordNum;             // +32
    uint16_t insNum;             // +34
    uint16_t patNum;             // +36
    uint16_t flags;              // +38
    uint16_t trackerVersion;     // +40 (0x1300 check)
    uint16_t fileFormat;         // +42 1 signed samples, else unsigned
    char scrm[4];                // +44 'SCRM'
    uint8_t globalVol;           // +48
    uint8_t initialSpeed;        // +49
    uint8_t initialTempo;        // +50
    uint8_t masterVol;           // +51 bit 7 stereo
    uint8_t unk52;               // +52 (ultra click removal)
    uint8_t defaultPan;          // +53 0xFC: channel pan table follows
    uint8_t unk54[10];           // +54
    uint8_t channelSettings[32]; // +64
};
#pragma pack(pop)
static_assert(sizeof(S3Mheader) == 0x60);

class S3mLoader {
public:
    // 0x4845F0: status message 303; header, orders (0xFE skipped, 0xFF
    // end), parapointers (* 16), channel settings -> pan, instruments
    // (C2SPD -> transpose + finetune through Mixer::freqToNote), packed
    // patterns, S3M effects -> MED commands.
    static void load(Song& song, MFile& f);
};

} // namespace med
