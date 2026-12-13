#include "Formats/SmfReader.h"

namespace med {

// 0x4A1F70
int SmfReader::readEvent(const uint8_t** cursor, uint8_t* runningStatus, int32_t* delta, const uint8_t** data)
{
    const uint8_t* p = *cursor;
    int32_t v = 0;
    uint8_t more;
    do {
        more = *p & 0x80;
        v = (*p++ & 0x7F) | (v << 7);
    } while (more);
    *delta = v;
    if (*p >= 0x80)
        *runningStatus = *p++;
    *data = p;
    int result = *runningStatus;
    switch (*runningStatus & 0xF0) {
    case 0x80:
    case 0x90:
    case 0xA0:
    case 0xB0:
    case 0xE0:
        *cursor = p + 2;
        return result;
    case 0xC0:
    case 0xD0:
        *cursor = p + 1;
        return result;
    case 0xF0:
        result -= 0xF0;
        if (result && (result -= 7) != 0) {
            result -= 8;
            if (!result) {
                // Meta: type, one length byte (not a VLQ), payload.
                result = p[1];
                *cursor = p + result + 2;
                return result;
            }
        } else {
            // SysEx F0 / F7: one length byte (not a VLQ), payload.
            p += *p + 1;
        }
        *cursor = p;
        return result;
    default:
        *cursor = p;
        return result;
    }
}

// 0x4A2070
int SmfReader::findNoteOff(const uint8_t* cursor, uint8_t status, uint8_t note, const uint8_t* end)
{
    int ticks = 0;
    uint8_t rs = status;
    if (cursor >= end)
        return 0;
    const uint8_t channel = status & 0xF;
    for (;;) {
        int32_t delta = 0;
        const uint8_t* data = nullptr;
        readEvent(&cursor, &rs, &delta, &data);
        ticks += delta;
        if ((rs & 0xF) == channel && ((rs & 0xF0) == 0x80 || ((rs & 0xF0) == 0x90 && !data[1])) && data[0] == note)
            return ticks;
        if (cursor >= end)
            return 0;
    }
}

} // namespace med
