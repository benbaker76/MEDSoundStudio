#include "framework/CtrlHelpers.h"

#include "dialogs/Dialog.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ui::ctrl {

// 0x44F0E0
void SetWindowTextSigned(Dialog& d, int id, int v)
{
    char s[20];
    std::snprintf(s, sizeof s, "%ld", long(v));
    d.SetText(id, s);
}

// 0x44F260
void SetWindowTextUnsigned(Dialog& d, int id, unsigned v)
{
    char s[20];
    std::snprintf(s, sizeof s, "%lu", static_cast<unsigned long>(v));
    d.SetText(id, s);
}

// 0x44F2D0
void SetWindowTextMidiBank(Dialog& d, int id, unsigned bank)
{
    char s[20];
    if (bank <= 0x7F)
        std::snprintf(s, sizeof s, "%lu", static_cast<unsigned long>(bank));
    else
        std::snprintf(s, sizeof s, "%lu/%lu", static_cast<unsigned long>(bank >> 7), static_cast<unsigned long>(bank & 0x7F));
    d.SetText(id, s);
}

// 0x44F340 (Hex-Rays lost the GetWindowText; read from its strings and calls)
unsigned GetWindowTextMidiBank(const Dialog& d, int id)
{
    const std::string t = d.Text(id).substr(0, 19);
    if (std::strchr(t.c_str(), '/')) {
        int msb = 0, lsb = 0;
        std::sscanf(t.c_str(), "%d/%d", &msb, &lsb);
        return unsigned(lsb + (msb << 7));
    }
    unsigned v = 0;   // MED left it as it was when sscanf found nothing: 0 here
    int n = 0;
    if (std::sscanf(t.c_str(), "%d", &n) == 1)
        v = unsigned(n);
    return v;
}

// 0x44F410
void SetWindowTextHex2(Dialog& d, int id, int v)
{
    char s[20];
    std::snprintf(s, sizeof s, "%02lX", static_cast<unsigned long>(unsigned(v)));
    d.SetText(id, s);
}

// 0x44F460
int GetWindowTextHex(const Dialog& d, int id)
{
    const std::string t = d.Text(id).substr(0, 19);
    int v = 0;
    for (char ch : t) {
        v *= 16;
        if (ch >= '0' && ch <= '9')
            v += ch - '0';
        else if (ch >= 'a' && ch <= 'f')
            v += ch - 87;
        else if (ch >= 'A' && ch <= 'F')
            v += ch - 55;
        else
            return v;   // already multiplied (MED's arithmetic)
    }
    return v;
}

// 0x44F520
std::string GetWindowTextAlloc(const Dialog& d, int id)
{
    return d.Text(id);
}

// 0x44F150
void SetScrollRange(Dialog& d, int id, int pos, const CtrlDesc& desc)
{
    d.SetRange(id, desc.minimum, desc.maximum);
    d.SetPos(id, pos);
}

// 0x44F1A0
int GetScrollPos(const Dialog& d, int id)
{
    return d.Pos(id);
}

// 0x44F560
void SetRadioGroup(Dialog& d, int index, const CtrlDesc* first)
{
    for (int i = 0;; i++) {
        d.Check(first->id, index == i);
        if (first[1].kind() != CtrlType::Radio)
            break;
        ++first;
    }
}

// 0x44F5D0
int GetRadioGroup(const Dialog& d, const CtrlDesc* first)
{
    for (int i = 0;; i++) {
        if (d.Checked(first->id))
            return i;
        if (first[1].kind() != CtrlType::Radio)
            return 0;   // BM_GETCHECK's 0 of the last one
        ++first;
    }
}

// 0x44F640
void ComboSetCurSel(Dialog& d, int id, int index)
{
    d.SetCurSel(id, index);
}

void ShowSigned(Dialog& d, CtrlDesc& c, int v) { SetWindowTextSigned(d, c.id, v); }
void ShowUnsigned(Dialog& d, CtrlDesc& c, int v) { SetWindowTextUnsigned(d, c.id, unsigned(v)); }
void ShowMidiBank(Dialog& d, CtrlDesc& c, int v) { SetWindowTextMidiBank(d, c.id, unsigned(v)); }
void ShowHex2(Dialog& d, CtrlDesc& c, int v) { SetWindowTextHex2(d, c.id, v); }
void ShowScroll(Dialog& d, CtrlDesc& c, int v) { SetScrollRange(d, c.id, v, c); }
void ShowRadio(Dialog& d, CtrlDesc& c, int v) { SetRadioGroup(d, v, &c); }
void ShowCheck(Dialog& d, CtrlDesc& c, int v) { d.Check(c.id, v != 0); }
void ShowComboSel(Dialog& d, CtrlDesc& c, int v) { ComboSetCurSel(d, c.id, v); }

int ReadSigned(Dialog& d, CtrlDesc& c) { return d.Int(c.id); }
int ReadUnsigned(Dialog& d, CtrlDesc& c)
{
    return int(std::strtoul(d.Text(c.id).c_str(), nullptr, 10));
}
int ReadMidiBank(Dialog& d, CtrlDesc& c) { return int(GetWindowTextMidiBank(d, c.id)); }
int ReadHex(Dialog& d, CtrlDesc& c) { return GetWindowTextHex(d, c.id); }
int ReadScroll(Dialog& d, CtrlDesc& c) { return GetScrollPos(d, c.id); }
int ReadRadio(Dialog& d, CtrlDesc& c) { return GetRadioGroup(d, &c); }
int ReadCheck(Dialog& d, CtrlDesc& c) { return d.Checked(c.id) ? 1 : 0; }
int ReadComboSel(Dialog& d, CtrlDesc& c) { return d.CurSel(c.id); }

} // namespace ui::ctrl
