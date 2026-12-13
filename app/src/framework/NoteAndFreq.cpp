#include "framework/NoteAndFreq.h"

#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Mixer.h>
#include <med/Player.h>
#include <med/Song.h>

#include <cstdlib>

namespace framework {

namespace {

// KeyMap::lookup (0x433810) on the player: noteFreq[finetune row][note],
// a note past 71 reading entry 71.
uint32_t NoteFrequency(uint8_t index, int fineTune)
{
    static med::Mixer::NoteFreqTable built = [] {
        med::Mixer::NoteFreqTable t{};
        med::Mixer::buildNoteFreqTable(t);
        return t;
    }();
    const med::Player* p = med::app().player.get();
    const med::Mixer::NoteFreqTable& t = p ? p->noteFreq : built;
    const size_t row = size_t(fineTune + 8);
    if (row >= t.size())
        return 0;
    return t[row][index <= 0x47 ? index : 0x47];
}

} // namespace

NoteAndFreq::NoteAndFreq() : edit_([this](uint32_t msg) { editMessage(msg); })
{
    edit_.SetNumber(true);   // ES_NUMBER (style 0x50802000)
    button_.changed = [this] { noteChanged(); };
    edit_.SetText("0");
}

void NoteAndFreq::showFreq()
{
    ++updating_;
    edit_.SetText(std::to_string(freq_));
    --updating_;
    Invalidate();
}

void NoteAndFreq::SetFreq(uint32_t freq)
{
    freq_ = freq;
    button_.SetNote(med::Mixer::freqToNote(freq, nullptr));
    showFreq();
}

// 0x495750
intptr_t NoteAndFreq::Message(uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    switch (msg) {
    case SetNoteMsg:
    case GetNoteMsg:
        return button_.Message(msg, wParam, lParam);
    case SetFreqMsg:
        SetFreq(uint32_t(lParam));
        return 0;
    case GetFreqMsg:
        if (lParam)
            *reinterpret_cast<uint32_t*>(lParam) = freq_;
        return 0;
    case EditSubclass::Commit:
    case EditSubclass::Revert:
        editMessage(msg);
        return 0;
    default:
        return 0;
    }
}

// WM_COMMAND with LOWORD 0: the NoteButton's note changed
void NoteAndFreq::noteChanged()
{
    if (updating_)
        return;
    const uint8_t note = button_.Note();
    if (note) {
        int fineTune = 0;
        if (const med::Song* song = med::app().curSong.get())
            fineTune = song->instruments[size_t(song->curInstrument)].fineTune;
        freq_ = NoteFrequency(uint8_t(note - 1), fineTune);
    } else {
        freq_ = 0;
    }
    showFreq();
    NotifyParent(0);
}

// 0x810A / 0x810B from the edit
void NoteAndFreq::editMessage(uint32_t msg)
{
    if (msg == EditSubclass::Commit) {
        // GetDlgItemInt(1, unsigned): the leading digits, 0 for none
        unsigned long v = std::strtoul(edit_.Text().c_str(), nullptr, 10);
        uint32_t f = v > 0xFFFF ? 0xFFFF : uint32_t(v);
        freq_ = f;
        button_.SetNote(med::Mixer::freqToNote(f, nullptr));
        NotifyParent(0);
    }
    showFreq();   // both: SetDlgItemInt(1, freq)
}

bool NoteAndFreq::KeyDown(const editor::Key& k)
{
    if (!Enabled())
        return false;
    if (editFocus_) {
        const bool used = edit_.KeyDown(k);
        Invalidate();
        return used;
    }
    // the NoteButton's keys; up, they go to the parent (WM_KEYDOWN to the
    // dialog: bubbles)
    return button_.KeyDown(k);
}

void NoteAndFreq::MouseEvent(const editor::Mouse& m)
{
    if (!Enabled() || m.button != editor::Mouse::Button::Left)
        return;
    if (m.kind == editor::Mouse::Kind::Down || m.kind == editor::Mouse::Kind::DoubleClick) {
        const bool onButton = m.x < split();
        if (onButton && editFocus_)
            edit_.FocusLost();   // the edit's WM_KILLFOCUS: 0x810A
        else if (!onButton)
            edit_.FocusGained();
        editFocus_ = !onButton;
        if (onButton)
            button_.SetPressed(true);
        Invalidate();
    } else if (m.kind == editor::Mouse::Kind::Up) {
        button_.SetPressed(false);
        Invalidate();
    }
}

void NoteAndFreq::Focus(bool gained)
{
    if (gained) {
        // WM_SETFOCUS: SetFocus(edit) (a click on the button moves it there after)
        if (editFocus_)
            edit_.FocusGained();
    } else {
        edit_.FocusLost();
        button_.SetPressed(false);
    }
    Invalidate();
}

void NoteAndFreq::SetEnabled(bool on)
{
    button_.SetEnabled(on);
    CustomControl::SetEnabled(on);
}

void NoteAndFreq::Paint(editor::Canvas& c)
{
    const float b = split();
    button_.PaintIn(c, 0, 0, b, c.Height());
    edit_.Paint(c, b, 0, c.Width() - b, c.Height(), Enabled());
}

// 0x495BC0 NoteAndFreq::registerClass
MED_UI_STARTUP(10)
{
    ui::RegisterCustomClass("NoteAndFreqClass", [] { return std::make_unique<NoteAndFreq>(); });
}

} // namespace framework
