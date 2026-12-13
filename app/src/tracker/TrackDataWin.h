// TrackDataWin (vftable 0xB6096C, 'OctaTrackerDataDispClass'): one track
// of the current block, a cell per line: "%s %2X%02X%04X" (note,
// instrument, command and its two argument bytes of the shown command
// page), the cursor column's caret, the selection.
#pragma once

#include "editor/GlWidget.h"
#include "tracker/TrackDispWin.h"

#include <cstdint>

namespace tracker {

class TrackDataWin : public TrackDispWin {
public:
    using TrackDispWin::TrackDispWin;

    // 0x4AABF0: the three gaps + 12 * charWidth + 6.
    int PreferredWidth() const override;
    // 0x4AAC20 (x, width; the rest was window creation).
    void Create(int x, int w);
    // 0x4AACF0: `parts` 1 the note and instrument, 2 the command, 3 both;
    // each field in its colour (or all in the note colour), the gaps
    // (configs 2201..2203) between them; an empty cell's zeros as dots,
    // dimmed towards the background.
    void DrawCellText(TrackerDC& dc, int x, int y, const char* text, uint8_t parts);
    // 0x4AB240
    void DrawLine(TrackerDC& dc, int y, int line) override;
    // 0x4AB460 drawSeparator: the right edge, above and below the edit line.
    void DrawExtra(TrackerDC& dc, int top, int bottom) override;
    // 0x4AB500
    int OnSetFocus();
    // 0x4AB520
    int OnKillFocus();
    // 0x4AB540: Left / Right move the column (0 note .. 8), Ctrl+Left to
    // column 0; else TrackerWin's.
    bool OnKeyDown(int vk);
    // 0x4AB620: to the TrackerWin (and so the main window).
    bool OnKeyUp();
    // 0x4AB650: 0x500 focus at column 0, 0x501 at column 8.
    int OnUserMsg(unsigned msg);
    // 0x4AB6A0: the caret, three characters wide on the note.
    void UpdateCaret() override;
    // 0x4AE790: the key typed in the cursor column of the edit line (see
    // the .cpp); 0 not used, 1 entered, 2 entered and to be previewed.
    int EnterNoteOrDigit(uint8_t note, int key, int instr, int volume) override;
    // 0x4AD630 (x, y in TrackerWin's client coordinates: MED mapped them)
    int OnLButtonDown(int x, int y);
    // 0x4AD720
    int OnLButtonDblClk(int x, int y);
    // 0x4AD770 (x, y: TrackerWin's; wx, wy: where the menu goes)
    int OnContextMenu(int x, int y, float wx, float wy);

    void PaintCaret(TrackerDC& dc);
    // The edit line's text as last drawn (for the caret's inverted cells).
    char editLineText[16] = {};

    int column = 0;       // +36 cursor column 0..8
    int caretWidth = 0;   // +40
    int caretX = 0;       // SetCaretPos
    int caretY = 0;
};

} // namespace tracker
