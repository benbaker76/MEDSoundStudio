// MED's SynthProgClass (synthProgCtrlWndProc 0x4A6E50, "Prog_Int" in its
// traces): the synth editor's "Synth Sequences" list, the volume and
// waveform programs side by side, one line per table position:
//
//     NNN HH vvv www      (line number in decimal and hex, then each
//                          table's byte as " XX" or a command mnemonic)
//
// It edits copies of the two tables: typed hex digits set a value, typed
// letters insert a command (and its argument line), Enter inserts a line,
// Del deletes one. The copies go back into the SynthSound when it loses
// the focus (0x507 to the dialog). It has a vertical scroll bar over the
// 128 lines (drawn here), and a caret on the column being edited.
#pragma once

#include "dialogs/CustomControls.h"

#include <med/SynthTable.h>

#include <cstdint>

namespace synthed {

class SynthProgCtrl : public ui::CustomControl {
public:
    // 0x4A4780
    SynthProgCtrl();

    void Paint(editor::Canvas& c) override;
    bool KeyDown(const editor::Key& k) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool Wheel(float dx, float dy, const editor::Mouse& at) override;
    void Focus(bool gained) override;

    // 0x500 / 0x501: the volume / waveform table to edit (nullptr: none,
    // the list is blank).
    void SetVolTable(int len, const uint8_t* table);
    void SetWfTable(int len, const uint8_t* table);
    // 0x503 / 0x504: the edited tables.
    void GetVolTable(int* len, const uint8_t** table) const;
    void GetWfTable(int* len, const uint8_t** table) const;
    // 0x502 (the dialog's Transf button): fillJumpGap, then the focus.
    void FillGap();
    // WM_KEYDOWN by virtual-key code (the dialog's Ins / Del buttons send
    // VK_RETURN / VK_DELETE).
    bool VirtualKeyDown(int vk);

private:
    // 0x4A47B0
    void dump() const;
    // 0x4A4870
    void cursorDown();
    // 0x4A48A0
    void updateScrollPos();
    // 0x4A48C0
    void updateCaret();
    // 0x4A4950
    void fillJumpGap();
    // 0x4A4A50
    void insertLine();
    // 0x4A4B30
    void deleteLine();
    // 0x4A6850
    void paint(editor::Canvas& c);
    // 0x4A6B10
    void redraw();
    // 0x4A6B40
    void onChar(char c);
    // WM_VSCROLL (SB_LINEUP 0 .. SB_THUMBTRACK 5)
    void vScroll(int code, int pos);
    // SetFocus(hwnd) from a button: the table edits are taken at once, as
    // the focus leaving again would have done.
    void tookFocus();
    void notifyParent(uint32_t msg);

    // the scroll bar's parts, in the window
    struct Bar {
        float x, top, bottom, arrow, thumbTop, thumbLen;
    };
    Bar bar() const;

    int32_t progLine_ = 0;       // +0   the caret's line in the window
    int32_t startLine_ = 0;      // +4   the first line shown (scroll position)
    med::SynthTableBytes vol_{}; // +8
    med::SynthTableBytes wf_{};  // +136
    int32_t volLen_ = 0;         // +264
    int32_t wfLen_ = 0;          // +268
    int32_t numLines_ = 0;       // +272 lines that fit the window
    int32_t column_ = 0;         // +276 the caret's column: 0..2 volume (command, high, low), 4..6 waveform
    bool loaded_ = false;        // +296 tables given ("enabled" in its trace)

    float cellW_ = 8, cellH_ = 16;   // g_app+23800 / +23804: the font's cell
    int dragOffset_ = -1;            // the thumb being dragged (px from its top)
};

} // namespace synthed
