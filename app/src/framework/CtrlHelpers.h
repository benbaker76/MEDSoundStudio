// The small control helpers of MED's dialog framework (0x44F0E0..0x44F640),
// by control id on a ui::Dialog, and as CtrlDesc show / read callbacks.
#pragma once

#include "framework/CtrlDesc.h"

#include <string>

namespace ui {

class Dialog;

namespace ctrl {

// 0x44F0E0 setWindowTextSigned: "%ld".
void SetWindowTextSigned(Dialog& d, int id, int v);
// 0x44F260 setWindowTextUnsigned: "%lu".
void SetWindowTextUnsigned(Dialog& d, int id, unsigned v);
// 0x44F2D0 setWindowTextMidiBank: a bank up to 127 as "%lu", else "%lu/%lu" (MSB / LSB).
void SetWindowTextMidiBank(Dialog& d, int id, unsigned bank);
// 0x44F340 getWindowTextMidiBank: "msb/lsb" -> msb * 128 + lsb, else "%d".
unsigned GetWindowTextMidiBank(const Dialog& d, int id);
// 0x44F410 setWindowTextHex2: "%02lX".
void SetWindowTextHex2(Dialog& d, int id, int v);
// 0x44F460 getWindowTextHex: hex digits up to the first other character.
int GetWindowTextHex(const Dialog& d, int id);
// 0x44F520 getWindowTextAlloc: the control's text.
std::string GetWindowTextAlloc(const Dialog& d, int id);
// 0x44F150 setScrollRange: range from the entry's min / max, position v.
void SetScrollRange(Dialog& d, int id, int pos, const CtrlDesc& desc);
// 0x44F1A0 getScrollPos.
int GetScrollPos(const Dialog& d, int id);
// 0x44F560 setRadioGroup: checks the index-th button of the radio group
// starting at `first` (the entries after it of type Radio).
void SetRadioGroup(Dialog& d, int index, const CtrlDesc* first);
// 0x44F5D0 getRadioGroup: the index of the checked one (the last index when none).
int GetRadioGroup(const Dialog& d, const CtrlDesc* first);
// 0x44F640 comboSetCurSel.
void ComboSetCurSel(Dialog& d, int id, int index);

// As CtrlDesc callbacks.
void ShowSigned(Dialog& d, CtrlDesc& c, int v);
void ShowUnsigned(Dialog& d, CtrlDesc& c, int v);
void ShowMidiBank(Dialog& d, CtrlDesc& c, int v);
void ShowHex2(Dialog& d, CtrlDesc& c, int v);
void ShowScroll(Dialog& d, CtrlDesc& c, int v);   // also track bars and spins
void ShowRadio(Dialog& d, CtrlDesc& c, int v);    // c is the group's first entry
void ShowCheck(Dialog& d, CtrlDesc& c, int v);
void ShowComboSel(Dialog& d, CtrlDesc& c, int v);
int ReadSigned(Dialog& d, CtrlDesc& c);           // GetDlgItemInt(signed)
int ReadUnsigned(Dialog& d, CtrlDesc& c);
int ReadMidiBank(Dialog& d, CtrlDesc& c);
int ReadHex(Dialog& d, CtrlDesc& c);
int ReadScroll(Dialog& d, CtrlDesc& c);
int ReadRadio(Dialog& d, CtrlDesc& c);
int ReadCheck(Dialog& d, CtrlDesc& c);
int ReadComboSel(Dialog& d, CtrlDesc& c);

} // namespace ctrl
} // namespace ui
