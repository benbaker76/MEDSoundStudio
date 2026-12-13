#include "framework/Keyboard.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Song.h>

#include <algorithm>
#include <cmath>

namespace framework {

namespace {

// byte_D53DD0: scan code -> semitone above the octave's C (-1: no note).
const int8_t kKeyToNote[56] = {
    -1, -1, -1, 13, 15, -1, 18, 20, 22, -1, 25, 27, -1, 30, -1, -1,   // 0x00..0x0F: 2 3 _ 5 6 7 _ 9 0 _ =
    12, 14, 16, 17, 19, 21, 23, 24, 26, 28, 29, 31, -1, -1, -1, 1,    // 0x10..0x1F: Q..] ; S
    3, -1, 6, 8, 10, -1, 13, 15, -1, -1, -1, -1, 0, 2, 4, 5,          // 0x20..0x2F: D _ G H J _ L ; .. Z X C V
    7, 9, 11, 12, 14, 16, -1, -1,                                     // 0x30..0x37: B N M , . /
};

} // namespace

// 0x4AACD0 (ui.tracker's noteName)
std::string NoteName(uint8_t note)
{
    static const char* const kNames[] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};
    static const char* const kSpecial[] = {"STP", "DEF", "11k", "22k", "44k"};
    if (note == 0)
        return "\xC2\xB7\xC2\xB7\xC2\xB7";   // "···"
    if (note <= 127) {
        const int octave = (note - 1) / 12 - 1;
        return std::string(kNames[(note - 1) % 12]) + (octave < 0 ? '~' : char('0' + octave));
    }
    if (note <= 0x84)
        return kSpecial[note - 128];
    return "???";
}

void DrawNoteText(editor::Canvas& c, const std::string& text, float x, float y, uint32_t rgb, float em)
{
    const std::string dot = "\xC2\xB7";
    const float cw = c.CellWidth(em), ch = c.CellHeight(em);
    std::string plain;
    int col = 0;
    for (size_t i = 0; i < text.size(); col++) {
        if (text.compare(i, dot.size(), dot) == 0) {
            const float d = std::max(2.0f, std::round(cw * 0.18f));
            c.Fill(x + float(col) * cw + (cw - d) / 2, y + (ch - d) / 2, d, d, rgb);
            plain += ' ';
            i += dot.size();
        } else {
            plain += text[i++];
        }
    }
    c.Text(plain, x, y, rgb, em);
}

// 0x46F6F0 (ui.tracker's keyToNote)
uint8_t KeyToNote(int scanKey, bool shift)
{
    med::Song* song = med::app().curSong.get();
    if (scanKey == 33 && song) {
        if (!shift)
            return 0x81;
        return song->instruments[size_t(song->curInstrument)].checkFreq();
    }
    if (shift) {
        switch (scanKey) {
        case 2: return 0x82;
        case 3: return 0x83;
        case 5: return 0x84;
        case 31: return 0x80;
        default: break;
        }
    }
    if (scanKey < 0 || scanKey >= 56 || kKeyToNote[scanKey] == -1)
        return 0;
    const int v = med::Config::getValue(1700);
    const int n = kKeyToNote[scanKey] + 12 * v + 1;
    return n >= 128 ? 0 : uint8_t(n);
}

} // namespace framework
