// HexEdit_Int: MED's "HexEditClass" (hexEditWndProc 0x4A9350, registered by
// registerHexEditClass 0x4A9B50), the MIDI message editor's byte view of the
// current sub-song's current MIDI message ("%06lX:" offsets, " %02lX"
// bytes), edited in place with the hex keys, and its MIDI-in capture.
//
// Its window messages, kept as methods: 0x500 Refresh (redraw, scroll range,
// caret), 0x501 SetCapture (push / pop its MIDI-in sink), 0x502 / 0x503 the
// captured short message / system exclusive data (from the sink, on the UI
// thread here).
#pragma once

#include "dialogs/CustomControls.h"

#include <med/MidiIn.h>

#include <cstdint>
#include <vector>

namespace med {
struct MidiDump;
}

namespace settings {

class HexEdit_Int : public ui::CustomControl {
public:
    // 0x4A82B0 (WM_CREATE's part: 0x4A9350 case 1)
    HexEdit_Int();
    // 0x4A81D0: an open capture is stopped.
    ~HexEdit_Int() override;

    void Paint(editor::Canvas& c) override;
    bool KeyDown(const editor::Key& k) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool Wheel(float dx, float dy, const editor::Mouse& at) override;
    void Focus(bool gained) override;
    void Resized(float w, float h) override;
    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;

    // 0x500: InvalidateRect, updateScrollBar, updateCaret.
    void Refresh();
    // 0x501
    void SetCapture(bool on);
    // 0x502
    void CapturedShort(uint32_t msg);
    // 0x503
    void CapturedSysex(const std::vector<uint8_t>& data);
    bool Capturing() const { return capturing_; }

    // 0x4A9B50
    static void registerClass();

private:
    // 0x4A8240: columns / rows from the size and the font's cell;
    // bytes per row = (columns - 7) / 3.
    void recalcLayout();
    // 0x4A8E60: the cursor kept inside the message; the caret placed.
    void updateCaret();
    // 0x4A8F20: SetScrollInfo (range = size / bytes per row, page = rows,
    // pos = top / bytes per row): kept for the scroll indicator.
    void updateScrollBar();
    // WM_VSCROLL 0x115 (code: SB_LINEUP .. SB_THUMBTRACK).
    void vscroll(int code, int pos);

    int top_ = 0;          // +4  first byte shown (a multiple of bytesPerRow_)
    int cursor_ = 0;       // +8
    bool lowNibble_ = false;   // +12
    int cols_ = 0;         // +16
    int rows_ = 0;         // +20
    int bytesPerRow_ = 0;  // +24
    bool capturing_ = false;   // +28
    med::MessageEditorMidiSink sink_;   // +32 (HexEdit_Int::MidiSink)

    // the font cell (MED: g_app+23800 / +23804, SYSTEM_FIXED_FONT's)
    float cw_ = 8, ch_ = 15;
    int scrollMax_ = 0, scrollPage_ = 0, scrollPos_ = 0;
    bool caretShown_ = false;
};

// 0x4A8E20: the current sub-song's current MIDI message, nullptr if none.
med::MidiDump* midiMsgEd_currentDump();

} // namespace settings
