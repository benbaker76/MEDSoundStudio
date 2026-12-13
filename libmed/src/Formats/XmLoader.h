// FastTracker 2 XM import (0x485480).
#pragma once

#include <cstdint>

namespace med {

class MFile;
class Song;

class XmLoader {
public:
    // 0x485480: status message 304, debugTrace "Loading XM called %s";
    // header size check (OM_Error_File 245), song length / channels /
    // patterns / instruments / flags / tempo / BPM, order table, packed
    // patterns, instruments with delta-coded samples, XM effects -> MED
    // commands (with per-channel effect memory).
    static void load(Song& song, MFile& f);

private:
    // g_xmEffectMemory 0xDC82B8 (int[256], cleared per load): despite its
    // name only used as "instrument seen in the patterns" flags (index =
    // instrument number, set to 1). The per-channel effect memory is a
    // local table cleared per pattern.
    static inline int32_t effectMemory[256] = {};
};

} // namespace med
