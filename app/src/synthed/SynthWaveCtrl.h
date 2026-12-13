// MED's SynthWaveClass (synthWaveCtrlWndProc 0x4A4080): the synth editor's
// two waveform views, 1240 (the sound's current wave) and 1241 (the scratch
// wave). It shows a copy of a wave, 128 px wide and 64 / 128 / 256 px high
// (one pixel per sample, 8-bit precision), and edits it with the mouse in
// MED.cfg's draw mode (2101): pixel by pixel, a straight line, or a range
// selection. Its edits go to the dialog as MED's messages 0x501..0x506
// (SynthEdDlg::OnUserMessage); the dialog's calls to it, 0x500..0x505, are
// the methods below.
#pragma once

#include "dialogs/CustomControls.h"

#include <med/SynthSound.h>

#include <string>

namespace synthed {

class SynthWaveCtrl : public ui::CustomControl {
public:
    // 0x4A3980
    SynthWaveCtrl();

    void Paint(editor::Canvas& c) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool KeyDown(const editor::Key& k) override;

    // 0x500: show a copy of `w` (nullptr: no wave, the window text instead).
    void SetWave(const med::SynthWave* w);
    // 0x501: copy the edited wave into `dst`.
    void GetWave(med::SynthWave* dst) const;
    // 0x502: the selected range (-1 keeps a bound).
    void SetRange(int start, int end);
    // 0x503 / 0x504: the active one of the two (the focus frame).
    void SetActive(bool on);
    // 0x505
    void GetRange(int* start, int* end) const;
    // SetWindowTextA: what shows while there is no wave.
    void SetWindowText(const std::string& text);

private:
    // WM_CREATE: where the wave sits in the window.
    void layout();
    // 0x4A39F0
    void drawFrame(editor::Canvas& c);
    // 0x4A3B90
    void drawWave(editor::Canvas& c);
    // the wave, its end marker and the zero line in the given colours
    void drawSamples(editor::Canvas& c, uint32_t ink);
    // 0x4A3CC0
    void onMouseEdit(int x, int y);
    // 0x4A4040
    void redraw();
    int sampleY(int16_t s) const;
    // SendMessageA(GetParent(hwnd), msg, GetDlgCtrlID(hwnd), lParam)
    void notifyParent(uint32_t msg, intptr_t lParam);

    int x_ = 0;                  // +0   the wave's left edge
    int y_ = 0;                  // +4   its top
    int h_ = 0;                  // +8   its height: 64, 128 or 256
    bool active_ = false;        // +12  (the dialog's current wave view: focus frame, selection shown)
    bool drawing_ = false;       // +13  mouse captured
    bool lineMode_ = false;      // +14
    bool lineShown_ = false;     // +15  the rubber band is on screen
    bool selecting_ = false;     // +16
    bool inverted_ = false;      // +17  the selection is drawn inverted
    bool hasWave_ = false;       // +18
    med::SynthWave wave_;        // +20 length, +24 samples
    int lineX0_ = 0, lineY0_ = 0, lineX1_ = 0, lineY1_ = 0;   // +284 .. +296 (window coordinates)
    int start_ = 0, end_ = 0;    // +300, +304 the selected range
    std::string text_;           // the window text (DrawText when there is no wave)
};

} // namespace synthed
