#include "tracker/NoteEntry.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/Player.h>
#include <med/Song.h>

#include <SDL3/SDL.h>

namespace tracker {

namespace {

// g_keyToNoteTable (byte_D53DD0): by scan code, the semitone above the
// keyboard octave's C, 0xFF none.
constexpr uint8_t kKeyToNote[60] = {
    0xFF, 0xFF, 0xFF, 0x0D, 0x0F, 0xFF, 0x12, 0x14, 0x16, 0xFF, 0x19, 0x1B, 0xFF, 0x1E, 0xFF, 0xFF,
    0x0C, 0x0E, 0x10, 0x11, 0x13, 0x15, 0x17, 0x18, 0x1A, 0x1C, 0x1D, 0x1F, 0xFF, 0xFF, 0xFF, 0x01,
    0x03, 0xFF, 0x06, 0x08, 0x0A, 0xFF, 0x0D, 0x0F, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x02, 0x04, 0x05,
    0x07, 0x09, 0x0B, 0x0C, 0x0E, 0x10, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00,
};

int g_previewRoundRobin = 0;   // 0xDC7FF8

} // namespace

bool ShiftDown() { return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0; }
bool ControlDown() { return (SDL_GetModState() & SDL_KMOD_CTRL) != 0; }
bool AltDown() { return (SDL_GetModState() & SDL_KMOD_ALT) != 0; }
bool LeftControlDown() { return (SDL_GetModState() & SDL_KMOD_LCTRL) != 0; }

int ScanCode(const editor::Key& k)
{
    switch (editor::keys::VirtualKey(k)) {
    case '1': return 0x02; case '2': return 0x03; case '3': return 0x04; case '4': return 0x05;
    case '5': return 0x06; case '6': return 0x07; case '7': return 0x08; case '8': return 0x09;
    case '9': return 0x0A; case '0': return 0x0B; case 0xBD: return 0x0C; case 0xBB: return 0x0D;
    case 'Q': return 0x10; case 'W': return 0x11; case 'E': return 0x12; case 'R': return 0x13;
    case 'T': return 0x14; case 'Y': return 0x15; case 'U': return 0x16; case 'I': return 0x17;
    case 'O': return 0x18; case 'P': return 0x19; case 0xDB: return 0x1A; case 0xDD: return 0x1B;
    case 'A': return 0x1E; case 'S': return 0x1F; case 'D': return 0x20; case 'F': return 0x21;
    case 'G': return 0x22; case 'H': return 0x23; case 'J': return 0x24; case 'K': return 0x25;
    case 'L': return 0x26; case 0xBA: return 0x27; case 0xDE: return 0x28; case 0xC0: return 0x29;
    case 0xDC: return 0x2B;
    case 'Z': return 0x2C; case 'X': return 0x2D; case 'C': return 0x2E; case 'V': return 0x2F;
    case 'B': return 0x30; case 'N': return 0x31; case 'M': return 0x32; case 0xBC: return 0x33;
    case 0xBE: return 0x34; case 0xBF: return 0x35;
    case ' ': return 0x39;
    default: return 0;
    }
}

// 0x46F6F0
int8_t keyToNote(int a1)
{
    med::Song* song = med::app().curSong.get();
    if (a1 == 33 && song) {
        if (!ShiftDown())
            return int8_t(-127);
        return int8_t(song->instruments[size_t(song->curInstrument)].checkFreq());
    }
    if (ShiftDown()) {
        switch (a1) {
        case 2: return int8_t(-126);
        case 3: return int8_t(-125);
        case 5: return int8_t(-124);
        case 31: return int8_t(-128);   // 0x80
        default: break;
        }
    }
    if (a1 >= 56 || kKeyToNote[a1] == 0xFF)
        return 0;
    const int v2 = med::Config::getValue(1700);
    const int n = int8_t(kKeyToNote[a1]) + 12 * v2 + 1;
    return n >= 128 ? 0 : int8_t(n);
}

// 0x4704F0
void previewNote(uint8_t a1, unsigned a2, int a3)
{
    med::Song* song = med::app().curSong.get();
    med::Player* player = med::app().player.get();
    if (!song || !player || a1 == 0x80 || a2 >= unsigned(med::MaxInstruments))
        return;
    if (song->instruments[a2].type == med::InstrumentType::Sample && !song->samples[a2])
        return;
    if (!player->playing && med::Config::getValue(1711) && !med::Config::getValue(1701)) {
        med::Block* b = song->curSubSong ? song->curSubSong->getCurrentBlock() : nullptr;
        if (b) {
            a3 = g_previewRoundRobin % b->numTracks;
            ++g_previewRoundRobin;
        }
    }
    player->queueNote(song, a1, a3, int(a2));
}

// 0x4AB750
int editStepLines(int a1)
{
    if (!med::Config::getValue(1702))
        return 1;
    const int v1 = med::Config::getValue(1708);
    int v2 = 0;
    int v3 = v1;
    if (v1) {
        do {
            --v3;
            ++v2;
            ++a1;
        } while ((!med::Config::getValue(1710) || a1 % v1) && v3);
    }
    return v2;
}

// 0x4AB7B0
int editStepLinesBack(int a1)
{
    if (!med::Config::getValue(1702))
        return 1;
    const int v1 = med::Config::getValue(1708);
    int v2 = 0;
    int v3 = v1;
    if (v1) {
        do {
            --v3;
            ++v2;
            --a1;
        } while ((!med::Config::getValue(1710) || a1 % v1) && v3);
    }
    return v2;
}

// 0x4AACD0
std::string noteName(uint8_t a1)
{
    static const char* const kNames[] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};
    static const char* const kSpecial[] = {"STP", "DEF", "11k", "22k", "44k"};
    if (a1 == 0)
        return "\xB7\xB7\xB7";
    if (a1 <= 127) {
        const int octave = (a1 - 1) / 12 - 1;
        return std::string(kNames[(a1 - 1) % 12]) + (octave < 0 ? '~' : char('0' + octave));
    }
    if (a1 <= 0x84)
        return kSpecial[a1 - 128];
    return "???";
}

// 0x433810
uint16_t KeyMapLookup(const med::Player& player, uint8_t a2, int a3)
{
    const auto& row = player.noteFreq[size_t(a3 + 8)];
    return a2 <= 0x47 ? row[a2] : row[71];
}

// 0x4341F0
void SelState::reset()
{
    b = 0;
    a = 0;
    med::host().refreshControl(1413);
    med::host().refreshControl(1417);
    med::host().refreshControl(1421);
}

} // namespace tracker
