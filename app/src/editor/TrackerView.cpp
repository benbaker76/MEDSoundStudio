#include "editor/TrackerView.h"

#include <med/AppState.h>
#include <med/Player.h>
#include <med/Song.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>

namespace editor {

namespace {

gfx::Color C(uint32_t rgb) { return gfx::Color::Rgb(rgb); }

// The atlases are ASCII: MED's middle dot (Latin-1 0xB7, its empty note
// "···") is drawn as a small square in its cell.
constexpr char kDot = '\x01';

void DrawText(gfx::MsdfText& text, const std::string& s, float x, float y, float cw, float ch, gfx::Color c)
{
    std::string plain = s;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == kDot) {
            plain[i] = ' ';
            const float d = std::max(2.0f, std::round(cw * 0.18f));
            text.FillRect({x + float(i) * cw + (cw - d) / 2, y + (ch - d) / 2, d, d}, c);
        }
    }
    text.Text(plain.c_str(), x, y, cw, ch, c);
}

} // namespace

// MED's g_noteNames (0xD59B10): 0 "···", 1..127 C-~ .. F#9 ('~' is octave
// -1), then STP, DEF, 11k, 22k, 44k; past 0x84 "???" (TrackDataWin 0x4AACD0).
std::string TrackerView::NoteText(uint8_t note)
{
    static const char* const kNames[] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};
    static const char* const kSpecial[] = {"STP", "DEF", "11k", "22k", "44k"};
    if (note == 0)
        return std::string(3, kDot);
    if (note <= 127) {
        const int octave = (note - 1) / 12 - 1;
        return std::string(kNames[(note - 1) % 12]) + (octave < 0 ? '~' : char('0' + octave));
    }
    if (note <= 0x84)
        return kSpecial[note - 128];
    return "???";
}

void TrackerView::MoveLines(int delta)
{
    med::Song* song = med::app().curSong.get();
    if (!song || !song->curSubSong)
        return;
    med::PlayPosition& pos = song->curSubSong->position;
    std::lock_guard<std::recursive_mutex> g(pos.lock);
    const med::SubSong& ss = *song->curSubSong;
    if (pos.block < 0 || size_t(pos.block) >= ss.blocks.size())
        return;
    const int lines = ss.blocks[size_t(pos.block)]->numLines;
    pos.setLine(((pos.line + delta) % lines + lines) % lines);
}

void TrackerView::MoveTrack(int delta)
{
    med::Song* song = med::app().curSong.get();
    if (!song || !song->curSubSong)
        return;
    track_ = std::clamp(track_ + delta, 0, song->curSubSong->numTracks - 1);
    med::app().edit.track = track_;
}

void TrackerView::Draw(gfx::MsdfText& text, const gfx::Rect& area, float scale)
{
    text.FillRect(area, C(theme_.ground));
    med::Song* song = med::app().curSong.get();
    if (!song || !song->curSubSong)
        return;
    med::SubSong& ss = *song->curSubSong;

    int blockIndex, line;
    {
        std::lock_guard<std::recursive_mutex> g(ss.position.lock);
        blockIndex = ss.position.block;
        line = ss.position.line;
    }
    if (blockIndex < 0 || size_t(blockIndex) >= ss.blocks.size())
        return;
    const med::Block& b = *ss.blocks[size_t(blockIndex)];

    // MED.cfg "Display Options: Tracker Font = Courier/12/-16": 16 px to the
    // em (LOGFONT height -16); Liberation Mono has Courier New's metrics.
    // Cells as VT3 sizes them: the face's advance, 1.125 em lines.
    const float em = 16.0f * scale;
    text.SetNaturalSize(em);
    const float cw = std::round(text.FaceAdvance() * em);
    const float ch = std::round(em * 1.125f);
    const float pad = std::round(6.0f * scale);
    const int lpb = std::max<int>(1, ss.tempo.linesPerBeat);

    // The header: block number and name, then each track's number.
    const float headerH = ch + pad;
    text.FillRect({area.x, area.y, area.w, headerH}, C(theme_.header));
    char buf[64];
    std::snprintf(buf, sizeof buf, "%03d", blockIndex);
    const float lineNumW = 4 * cw;
    const float cellChars = 12;   // "C-4 130C0100"
    const float trackW = (cellChars + 1) * cw + pad;
    DrawText(text, buf, area.x + pad, area.y + pad / 2, cw, ch, C(theme_.headerText));
    for (int t = 0; t < b.numTracks; t++) {
        const float x = area.x + pad + lineNumW + float(t) * trackW;
        if (x > area.x + area.w)
            break;
        std::snprintf(buf, sizeof buf, "Track %02d", t + 1);
        DrawText(text, buf, x, area.y + pad / 2, cw, ch, C(theme_.headerText));
    }

    // The lines, the edit / play line in the middle.
    const float top = area.y + headerH;
    const float viewH = area.h - headerH;
    const int rows = int(viewH / ch) + 1;
    const int middle = rows / 2;
    const float midY = top + float(middle) * ch;
    text.FillRect({area.x, midY, area.w, ch}, C(theme_.cursorLine));
    for (int r = 0; r < rows; r++) {
        const int l = line - middle + r;
        if (l < 0 || l >= b.numLines)
            continue;
        const float y = top + float(r) * ch;
        const bool cur = l == line;
        if (!cur && l % lpb == 0)
            text.FillRect({area.x, y, area.w, ch}, C(theme_.beatLine));
        std::snprintf(buf, sizeof buf, "%03d", l);
        DrawText(text, buf, area.x + pad, y, cw, ch, C(cur ? theme_.cursorText : theme_.lineNumber));
        for (int t = 0; t < b.numTracks; t++) {
            const float x = area.x + pad + lineNumW + float(t) * trackW;
            if (x > area.x + area.w)
                break;
            const size_t cell = size_t(l) * size_t(b.numTracks) + size_t(t);
            const med::NoteCell& n = b.notes[cell];
            const med::CmdCell& c = b.cmdPages.empty() ? med::CmdCell{} : b.cmdPages[0][cell];
            // MED: a note-less cell with an instrument shows "-|-" (0xB60948).
            const std::string note = (n.note == 0 && n.instr) ? std::string("-|-") : NoteText(n.note);
            DrawText(text, note, x, y, cw, ch, C(cur ? theme_.cursorText : n.note ? theme_.note : theme_.empty));
            std::snprintf(buf, sizeof buf, "%2X", n.instr);
            DrawText(text, n.instr ? buf : std::string(2, kDot), x + 4 * cw, y, cw, ch,
                     C(cur ? theme_.cursorText : n.instr ? theme_.instr : theme_.empty));
            const bool hasCmd = c.cmd || c.arg1 || c.arg2;
            std::snprintf(buf, sizeof buf, "%02X%04X", c.cmd, unsigned(c.arg2 + (c.arg1 << 8)));
            DrawText(text, buf, x + 6 * cw, y, cw, ch,
                     C(cur ? theme_.cursorText : hasCmd ? theme_.command : theme_.empty));
            if (t + 1 < b.numTracks)
                text.FillRect({x + trackW - pad / 2 - 1, top, std::max(1.0f, scale), viewH}, C(theme_.separator));
        }
    }
}

bool TrackerView::KeyDown(const Key& k)
{
    // The first keys of TrackerWin's handler; the rest come with its port.
    if (k.text == keys::Up) { MoveLines(-1); return true; }
    if (k.text == keys::Down) { MoveLines(1); return true; }
    if (k.text == keys::PageUp) { MoveLines(-16); return true; }
    if (k.text == keys::PageDown) { MoveLines(16); return true; }
    if (k.text == keys::Left) { MoveTrack(-1); return true; }
    if (k.text == keys::Right) { MoveTrack(1); return true; }
    return false;
}

bool TrackerView::Wheel(float, float dy, const Mouse&)
{
    MoveLines(dy > 0 ? 1 : -1);
    Invalidate();
    return true;
}

} // namespace editor
