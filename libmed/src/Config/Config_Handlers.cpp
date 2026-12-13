// The free functions of med/Config.h: MED.cfg's text handlers (window and
// dialog positions, default directories, tracker font) and parseKeyToken.
#include "med/Config.h"

#include "med/Host.h"
#include "med/MFile.h"

#include "Config/AsciiUtil.h"

#include <cstdio>
#include <cstring>

namespace med {

namespace {

// g_windowPosTable (D59DA0), 24-byte entries.
WindowPosEntry g_windowPosTable[] = {
    {"Main", 5},
    {"Track Properties", 1},
    {"Sample Editor", 2},
    {"MIDI Message Editor", 3},
    {"Instrument Pool", 4},
    {"Instrument List", 6},
    {nullptr, 0, 0, 0, 0, 0, false},
};

constexpr int32_t DialogPosUnset = 0x7FFFFFF;

// g_dialogPositions (D504D0), 20-byte entries {name, dialog id, x, y, w, h}.
// The resizable dialogs start with width = height = 1.
DialogPosEntry g_dialogPositions[] = {
    {"About", 0x71, DialogPosUnset, DialogPosUnset, 0, 0},
    {"External", 0xBC, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Languages", 0xC0, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Annotation", 0x73, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Block Properties", 0x76, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Block List", 0x7B, DialogPosUnset, DialogPosUnset, 1, 1},
    {"Display settings", 0x9D, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Effects", 0x92, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Expand/Shrink Block", 0xB1, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Find or Replace", 0x9B, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Generate Slides", 0xA2, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Insert Command", 0xA1, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Instrument Properties", 0x72, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Instrument Pool Properties", 0x94, DialogPosUnset, DialogPosUnset, 0, 0},
    {"MIDI File Load settings", 0xB2, DialogPosUnset, DialogPosUnset, 0, 0},
    {"MIDI Patch Names", 0x7C, DialogPosUnset, DialogPosUnset, 1, 1},
    {"MIDI Controller settings", 0xAA, DialogPosUnset, DialogPosUnset, 0, 0},
    {"MIDI Message Editor", 0xAD, DialogPosUnset, DialogPosUnset, 1, 1},
    {"MIDI settings", 0xAB, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Miscellaneous Options", 0x9C, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Playing Sequence", 0x78, DialogPosUnset, DialogPosUnset, 1, 1},
    {"Programmable Keys", 0xA3, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Playing Sequence Command", 0x9A, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Record Song as Sample", 0x93, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Section Sequence", 0x7A, DialogPosUnset, DialogPosUnset, 1, 1},
    {"Sample Editor Add Workspace", 0x8A, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Adjust DC", 0x80, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Chord", 0x89, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Compand", 0xA9, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Create Noise", 0x84, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Echo", 0x88, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Filter", 0x82, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Mix", 0x86, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor New", 0x8B, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Pitch Change", 0x83, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Record", 0x8C, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor settings", 0x85, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Timestretch", 0xA8, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Sample Editor Volume", 0x81, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Keyboard settings", 0x77, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Playback settings", 0x74, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Song Properties", 0x75, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Song List", 0x97, DialogPosUnset, DialogPosUnset, 1, 1},
    {"Synth Editor Change Volume", 0x90, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Synth Editor Stretch", 0x91, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Synth Editor", 0x8E, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Tempo", 0x8D, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Transpose", 0x99, DialogPosUnset, DialogPosUnset, 0, 0},
    {"Volume Echo", 0xA0, DialogPosUnset, DialogPosUnset, 0, 0},
    {nullptr, 0, 0, 0, 0, 0},
};

// The quoted name at the start of a position line, as both handlers read
// it: an optional '"', then up to 99 characters until '"', ',', CR, LF or
// the end; a closing '"' is skipped. Returns the rest of the line.
const char* readPosName(const char* line, char (&name)[100])
{
    const char* p = line;
    if (*line == '"')
        p = line + 1;
    char* q = name;
    while (q < name + 99) {
        char c = *p;
        if (c == '"' || c == ',' || c == '\r' || c == '\n' || c == 0)
            break;
        *q++ = c;
        ++p;
    }
    *q = 0;
    if (*p == '"')
        ++p;
    return p;
}

std::string g_defaultModuleDir;      // DC4C30 char[261]
std::string g_defaultInstrumentDir;  // DC4A20 char[261]

// The common body of 0x460E90 / 0x460F20.
void defaultDirHandler(std::string& dir, int ctrlId, const char* value, MFile* out)
{
    if (value) {
        if (*value) {
            // strncpy 261, byte 260 = 0
            dir.assign(value, strnlen(value, 260));
            host().refreshControl(ctrlId);
        }
    } else {
        out->writeU8('"');
        out->writeString(dir);
        out->writeU8('"');
    }
}

TrackerFont g_trackerFont;

} // namespace

WindowPosEntry* windowPositions()
{
    return g_windowPosTable;
}

DialogPosEntry* dialogPositions()
{
    return g_dialogPositions;
}

// 0x4AFDA0
WindowPosEntry* windowPos_find(int32_t id)
{
    for (WindowPosEntry* e = g_windowPosTable; e->name; ++e) {
        if (e->id == id)
            return e;
    }
    return nullptr;
}

// 0x4AFDD0
void windowPos_parseOrSave(const char* line, MFile* out)
{
    if (line) {
        if (!*line)
            return;
        char name[100];
        const char* p = readPosName(line, name);
        // MED scanned w and h with %ld into 16-bit variables; the low
        // halves are what it kept.
        long x = 0, y = 0, w = 0, h = 0, max = 0;
        if (std::sscanf(p, ",%ld,%ld,%ld,%ld,%ld", &x, &y, &w, &h, &max) != 5)
            return;
        for (WindowPosEntry* e = g_windowPosTable; e->name; ++e) {
            if (ascii::stricmp(e->name, name) == 0) {
                e->x = int32_t(x);
                e->y = int32_t(y);
                e->width = int16_t(w);
                e->height = int16_t(h);
                e->maximized = max != 0;
                return;
            }
        }
    } else {
        for (WindowPosEntry* e = g_windowPosTable; e->name; ++e) {
            if (e->x == 0x7FFFFFFF && e->y == 0x7FFFFFFF && !e->maximized)
                continue;
            char buf[100];
            std::snprintf(buf, sizeof buf, "WindowPosition = \"%s\",%ld,%ld,%ld,%ld,%ld\r\n", e->name,
                          long(e->x != 0x7FFFFFFF ? e->x : 0), long(e->y != 0x7FFFFFFF ? e->y : 0),
                          long(e->width), long(e->height), long(e->maximized != 0));
            out->writeString(buf);
        }
    }
}

// 0x44EA80 (DialogPositions::loadSaveLine)
void dialogPos_loadSaveLine(const char* line, MFile* out)
{
    if (line) {
        if (!*line)
            return;
        char name[100];
        const char* p = readPosName(line, name);
        long x = 0, y = 0, w = 0, h = 0;
        if (std::sscanf(p, ",%ld,%ld,%ld,%ld", &x, &y, &w, &h) != 4)
            return;
        for (DialogPosEntry* e = g_dialogPositions; e->name; ++e) {
            if (ascii::stricmp(e->name, name) == 0) {
                e->x = int32_t(x);
                e->y = int32_t(y);
                e->width = int16_t(w);
                e->height = int16_t(h);
                return;
            }
        }
    } else {
        for (DialogPosEntry* e = g_dialogPositions; e->name; ++e) {
            if (e->x == DialogPosUnset || e->y == DialogPosUnset)
                continue;
            char buf[100];
            std::snprintf(buf, sizeof buf, "DialogPosition = \"%s\",%ld,%ld,%ld,%ld\r\n", e->name, long(e->x),
                          long(e->y), long(e->width), long(e->height));
            out->writeString(buf);
        }
    }
}

std::string& defaultModuleDir()
{
    return g_defaultModuleDir;
}

std::string& defaultInstrumentDir()
{
    return g_defaultInstrumentDir;
}

// 0x460E90
void config_defaultModuleDir(const char* value, MFile* out)
{
    defaultDirHandler(g_defaultModuleDir, 1360, value, out);
}

// 0x460F20
void config_defaultInstrumentDir(const char* value, MFile* out)
{
    defaultDirHandler(g_defaultInstrumentDir, 1361, value, out);
}

TrackerFont& trackerFont()
{
    return g_trackerFont;
}

// 0x4B3AF0
void config_trackerFont(const char* value, MFile* out)
{
    if (value) {
        if (std::strcmp(value, "Default") == 0) {
            g_trackerFont = TrackerFont{};
            host().notify(MainMsg::TrackerDisplay);
            return;
        }
        char face[52];
        long lineHeight = 0, fontHeight = 0;
        if (std::sscanf(value, "%32[^/]/%ld/%ld", face, &lineHeight, &fontHeight) == 3) {
            g_trackerFont.face = face;
            g_trackerFont.lineHeight = int32_t(lineHeight);
            g_trackerFont.fontHeight = int32_t(fontHeight);
            host().notify(MainMsg::TrackerDisplay);
        }
    } else {
        // TrackerWin::fontInfo 0x4A9E90: the face and the two sizes.
        if (!g_trackerFont.face.empty()) {
            char buf[52];
            std::snprintf(buf, sizeof buf, "%s/%ld/%ld", g_trackerFont.face.c_str(), long(g_trackerFont.lineHeight),
                          long(g_trackerFont.fontHeight));
            out->writeString(buf);
        } else {
            out->writeString("Default");
        }
    }
}

// 0x41F990
uint16_t parseKeyToken(const char** p, int32_t* outVal)
{
    *outVal = 0;
    const char* s = *p;
    if (!s[0] || !s[1])
        return 0;
    uint16_t code = uint16_t(int16_t(int16_t(s[1]) | int16_t(int16_t(s[0]) << 8)));
    s += 2;
    *p = s;
    if (*s == ':') {
        ++s;
        *p = s;
        bool neg = false;
        if (*s == '-') {
            neg = true;
            *p = ++s;
        }
        for (; static_cast<signed char>(**p) >= '0'; ++*p) {
            char c = **p;
            if (c > '9')
                break;
            *outVal = c + 10 * *outVal - '0';
        }
        if (neg)
            *outVal = -*outVal;
    }
    while (**p == ' ')
        ++*p;
    return code;
}

} // namespace med
