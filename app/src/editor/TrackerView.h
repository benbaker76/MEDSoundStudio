// The tracker: the current block, its lines round the edit line (or the
// line playing), drawn with MSDF text in the layout of MED's TrackerWin
// (LineNumberWin, one TrackDispWin per track, TrackHdrWin headers): line
// numbers, then per track MED's cell text "%s %2X%02X%04X" (note,
// instrument, command, its two argument bytes).
//
// The first version: it shows and follows. Editing, selection, headers and
// the display settings come with the port of MED's tracker windows
// (analysis/modules/ui.tracker.c).
#pragma once

#include "editor/GlWidget.h"
#include "gfx/MsdfText.h"

#include <cstdint>
#include <string>

namespace med {
class Block;
}

namespace editor {

struct TrackerTheme {
    uint32_t ground = 0x101114;          // the view's background
    uint32_t text = 0x9AA0AC;
    uint32_t empty = 0x4C5260;           // "---" and zero fields
    uint32_t lineNumber = 0x7C818C;
    uint32_t beatLine = 0x1B1D23;        // every linesPerBeat-th line
    uint32_t cursorLine = 0x2A3140;      // the edit / play line
    uint32_t cursorText = 0xE5E9F0;
    uint32_t note = 0xE5E9F0;
    uint32_t instr = 0x88C0D0;
    uint32_t command = 0xEBCB8B;
    uint32_t header = 0x1E2128;
    uint32_t headerText = 0xC8CCD4;
    uint32_t separator = 0x2B2F38;
};

class TrackerView : public GlWidget {
public:
    void Paint(Canvas& c) override { Draw(c.Raw(), c.PixelArea(), c.Scale()); }
    bool KeyDown(const Key& k) override;
    bool Wheel(float dx, float dy, const Mouse& at) override;

    const TrackerTheme& Theme() const { return theme_; }
    void Draw(gfx::MsdfText& text, const gfx::Rect& area, float scale);

    // The edit cursor (block, line, track) while not following playback.
    int Line() const { return line_; }
    void MoveLines(int delta);
    void MoveTrack(int delta);

private:
    static std::string NoteText(uint8_t note);
    TrackerTheme theme_;
    int line_ = 0;
    int track_ = 0;
};

} // namespace editor
