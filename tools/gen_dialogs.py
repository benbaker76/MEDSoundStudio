#!/usr/bin/env python3
"""Generates MED's dialogs from MED.exe's DIALOG resources
(analysis/resources/en/resources.json) for Slint, controls where MED put
them:

  app/ui/generated/dialogs.slint   per dialog: global D<id> (shown, modal,
                                   title, c: one DlgCtrl per control, in
                                   template order), component D<id>Body (the
                                   controls, for a dialog docked in a panel)
                                   and D<id>Window (the body in a frame); the
                                   shared DlgCtrl, DialogEvents, and
                                   DialogLayer (every dialog, shown while
                                   its D<id>.shown)
  app/src/generated/Dialogs.h/.cpp each dialog's control ids (in model order)
                                   and the glue that reaches its global
  app/ui/main.slint (in place)     the import / re-export of the globals,
                                   between the "generated dialog exports"
                                   markers
  app/src/generated/HelpData.h/.cpp
                                   MED's balloon texts, help topics and
                                   command help strings
                                   (analysis/resources/en/help.json, from
                                   tools/extract_help.py)

Units: every MED dialog uses MS Sans Serif 8 (base units 6 x 13 at 96 DPI);
the layout uses BASE_X x BASE_Y for the wider UI font: x px = dlu * BASE_X / 4,
y px = dlu * BASE_Y / 8.

Controls: BUTTON push / check / radio / group box, STATIC text / frames /
etched lines, EDIT, COMBOBOX, LISTBOX, SCROLLBAR and msctls_trackbar32
(sliders), msctls_progress32, msctls_updown32 (merged with its buddy EDIT
into one up-down), and MED's own window classes (NoteButtonClass,
SynthWaveClass ...) as GL areas: slot = dialog id * 0x10000 + the control's
index in the model, drawn by the C++ class registered for the window class
(app/src/dialogs/CustomControls.h).

Events go to DialogEvents in Win32's terms, so a ported dialog procedure
gets what it got on Windows: command(dialog, control, code) with BN_CLICKED
0, EN_CHANGE 0x300, EN_KILLFOCUS 0x200 (MED's 0x810A commit), CBN_SELCHANGE
/ LBN_SELCHANGE 1, LBN_DBLCLK 2; scroll(dialog, control, value) for
up-downs, track bars and scroll bars; text(dialog, control, string) as an
edit is typed in. The close box and Esc are IDCANCEL (2); Enter is IDOK
(1) when the dialog has a control 1.

Edits are DlgEdit (app/ui/dlgedit.slint): MED's edit subclass, Enter /
Tab / focus lost commit (EN_KILLFOCUS 0x200, MED's 0x810A), Esc reverts
(0x810B), unless the control's `plain-edit` is set. A control with a
balloon text gets a DlgTip over it, shown while its `tip` is set.

    python3 tools/gen_dialogs.py        (outputs are committed)
"""
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = json.load(open(os.path.join(ROOT, "analysis", "resources", "en", "resources.json"), encoding="utf-8"))
HELP = json.load(open(os.path.join(ROOT, "analysis", "resources", "en", "help.json"), encoding="utf-8"))

# The port's own controls, in MED's terms (dlu, Win32 styles), inserted into
# a dialog before the control with id `before`, and their balloon texts.
PORT_CONTROLS = {
    # MIDI settings: follow the clock (and start / stop / continue / song
    # position) arriving on the input port.
    "171": [(1, {"helpId": 0, "exStyle": 0, "style": 0x50010003, "x": 203, "y": 82, "cx": 131, "cy": 12,
                 "id": 3001, "class": "BUTTON", "text": "Follow MIDI Clock In"})],
    # Record Song As Sample: every track to a file of its own.
    "147": [(1307, {"helpId": 0, "exStyle": 0, "style": 0x50010000, "x": 7, "y": 105, "cx": 73, "cy": 13,
                    "id": 3002, "class": "BUTTON", "text": "Record Stems"})],
}
# Room for them: these controls of the dialog (ids; those without one by
# their text) move down, and the dialog grows, by that much.
PORT_MOVES = {
    "147": (13, {1307, 1311, 1312, 1, "Recording Speed (% of Playing Speed):"}),
}
PORT_BALLOONS = {
    "3001": "Plays in time with MIDI clock arriving on the Input Port: another sequencer or drum "
            "machine starts, stops and continues MED and sets its tempo; song position "
            "messages move the play position.",
    "3002": "Records every track to a file of its own, all of the same length, from the start of the "
            "current song to where it ends or repeats. Muted tracks are left out.",
}
for _did, (_dy, _moved) in PORT_MOVES.items():
    RES["dialogs"][_did]["cy"] += _dy
    for _c in RES["dialogs"][_did]["controls"]:
        if _c["id"] in _moved or _c["text"] in _moved:
            _c["y"] += _dy
for _did, _adds in PORT_CONTROLS.items():
    _ctrls = RES["dialogs"][_did]["controls"]
    for _before, _c in _adds:
        _at = next(i for i, c in enumerate(_ctrls) if c["id"] == _before)
        _ctrls.insert(_at, _c)
HELP["balloons"].update(PORT_BALLOONS)
BALLOONS = {int(k) for k in HELP["balloons"]}
UI_OUT = os.path.join(ROOT, "app", "ui", "generated")
CPP_OUT = os.path.join(ROOT, "app", "src", "generated")
HEADER = "// Generated by tools/gen_dialogs.py from MED.exe's DIALOG resources. Do not edit.\n"

# Armadillo licensing dialogs: not ported.
DROPPED = {"182", "195"}   # "Registered Owner", "Plugin - MP3 Saving Disabled in Trial"

WS_VISIBLE, WS_DISABLED = 0x10000000, 0x08000000
UDS_AUTOBUDDY, UDS_ALIGNRIGHT, UDS_ALIGNLEFT = 0x10, 0x4, 0x8
ES_READONLY, ES_MULTILINE, ES_CENTER, ES_RIGHT = 0x800, 0x4, 0x1, 0x2
CBS_DROPDOWNLIST = 0x3
SBS_VERT = 0x1


# MS Sans Serif 8's base units are 6 x 13; the UI font Slint draws with
# (Win.ui-font-size) is wider and taller, so the dialogs are laid out on
# 7 x 15 base units to keep MED's texts from being cut.
BASE_X, BASE_Y = 7, 15

# Elements per generated part component (see gen_slint).
PART_LINES = 24


def px_x(d):
    return round(d * BASE_X / 4)


def px_y(d):
    return round(d * BASE_Y / 8)


# The product's name as it is written: MED's resources spell it "MED
# Soundstudio"; the port writes "MED SoundStudio". The install folder's name
# ('MED Soundstudio', in quotes, string 692) and the web addresses
# (medsoundstudio.co.uk) are left as they are.
def product_name(text):
    return re.sub(r"(?<!')MED Soundstudio", "MED SoundStudio", text)


def esc(s):
    s = product_name(str(s))
    return str(s).replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\r", "")


def label(t):
    """Win32 control text: '&' is the mnemonic ('&&' a literal &), '\\t' a tab."""
    t = str(t) if not isinstance(t, int) else ""
    return t.replace("&&", "\x00").replace("&", "").replace("\x00", "&").replace("\t", "    ")


def kind(c):
    cls = c["class"] if isinstance(c["class"], str) else str(c["class"])
    st = c["style"]
    if cls == "BUTTON":
        b = st & 0xF
        if b in (2, 3, 5, 6):
            return "check"
        if b in (4, 9):
            return "radio"
        if b == 7:
            return "group"
        return "button"
    if cls == "STATIC":
        s = st & 0x1F
        if s in (0, 1, 2, 0xB, 0xC):
            return "label"
        if s in (0x10, 0x11, 0x12):
            return "etched"
        if s in (4, 5, 6, 7, 8, 9):
            return "frame"
        return "image"   # SS_ICON / SS_BITMAP / owner-drawn
    if cls == "EDIT":
        return "edit"
    if cls == "COMBOBOX":
        return "combo"
    if cls == "LISTBOX":
        return "list"
    if cls in ("SCROLLBAR", "msctls_trackbar32"):
        return "slider"
    if cls == "msctls_progress32":
        return "progress"
    if cls == "msctls_updown32":
        return "updown"
    return "custom"


def signed_id(d, cid):
    """IDC_STATIC is -1: 0xFFFFFFFF in a DIALOGEX, 0xFFFF in a DIALOG."""
    if d["ex"]:
        return cid - (1 << 32) if cid >= (1 << 31) else cid
    return -1 if cid == 0xFFFF else cid


def plan(d):
    """The controls in template order, with an up-down merged into its buddy."""
    ctrls = []
    for c in d["controls"]:
        k = kind(c)
        e = dict(c, kind=k, buddy=None, id=signed_id(d, c["id"]))
        if k == "updown" and (c["style"] & UDS_AUTOBUDDY) and ctrls and ctrls[-1]["kind"] == "edit":
            ctrls[-1]["buddy"] = e   # drawn as one WinNumUpDown over the edit
            e["merged"] = True
        ctrls.append(e)
    return ctrls


def gen_slint():
    L = [HEADER, 'import { Win, WinDialog, WinButton, WinCheckBox, WinRadioButton, WinGroupFrame, WinLabel,',
         '         WinTextBox, WinNumUpDown, WinComboBox, WinListBox, WinTrackBar, WinProgressBar } from "../win.slint";',
         'import { GlArea } from "../glarea.slint";',
         'import { DlgEdit, DlgTip } from "../dlgedit.slint";', "",
         "// One control's state; a dialog's model has one per control, in MED's",
         "// template order (app/src/generated/Dialogs.cpp lists their ids).",
         "export struct DlgCtrl {", "    text: string,", "    checked: bool,", "    enabled: bool,",
         "    visible: bool,", "    value: int,", "    minimum: int,", "    maximum: int,", "    items: [string],", "    marker: int,   // a list's triangle-marked row (-1 none; MED's sequence lists)",
         "    index: int,",
         "    // the balloon text shown as a tooltip ('': none)", "    tip: string,",
         "    // an EDIT without MED's edit subclass (Enter / Esc go to the dialog)", "    plain-edit: bool,", "}", "",
         "export global DialogEvents {",
         "    // WM_COMMAND: BN_CLICKED 0, EN_KILLFOCUS 0x200, EN_CHANGE 0x300,",
         "    // CBN_SELCHANGE / LBN_SELCHANGE 1, LBN_DBLCLK 2.",
         "    callback command(int /* dialog */, int /* control */, int /* code */);",
         "    // An edit's text as it is typed.",
         "    callback text(int, int, string);",
         "    // WM_HSCROLL / WM_VSCROLL / UDN_DELTAPOS: the new position.",
         "    callback scroll(int, int, int);",
         "    // A number typed into an up-down's field, not yet set (scroll does that",
         "    // on Enter or when the field is left), and Esc or no number any more.",
         "    callback typed(int, int, int);",
         "    callback typing-dropped(int, int);",
         "    // A list or combo box selection (also sent as command code 1).",
         "    callback select(int, int, int);",
         "    // WM_HELP (F1 in the dialog).",
         "    callback help(int);",
         "}", "",
         ]
    windows = []
    for did, d in sorted(RES["dialogs"].items(), key=lambda kv: int(kv[0])):
        if did in DROPPED:
            continue
        ctrls = plan(d)
        g = f"D{did}"
        windows.append(did)
        L += [f"// DIALOG {did} \"{esc(d['caption'])}\" ({d['cx']} x {d['cy']} dlu)",
              f"export global {g} {{",
              "    in-out property <bool> shown;",
              "    // false: modeless (MED's CreateDialog windows), the window stays usable",
              "    in-out property <bool> modal: true;",
              f"    in-out property <string> title: \"{esc(d['caption'])}\";",
              "    in-out property <[DlgCtrl]> c;",
              "}", ""]
        body_at = len(L)
        for i, c in enumerate(ctrls):
            if c.get("merged"):
                continue
            k, cid = c["kind"], c["id"]
            x, y, w, h = px_x(c["x"]), px_y(c["y"]), px_x(c["cx"]), px_y(c["cy"])
            m = f"{g}.c[{i}]"
            geo = f"x: {x}px; y: {y}px; width: {w}px; height: {h}px;"
            vis = f"visible: {m}.visible;"
            txt = label(c["text"])
            if k == "button":
                L.append(f'    WinButton {{ {geo} {vis} text: {m}.text; enabled: {m}.enabled; '
                         f'clicked => {{ DialogEvents.command({did}, {cid}, 0); }} }}')
            elif k == "check":
                L.append(f'    WinCheckBox {{ {geo} {vis} text: {m}.text; enabled: {m}.enabled; checked: {m}.checked; '
                         f'toggled => {{ DialogEvents.command({did}, {cid}, 0); }} }}')
            elif k == "radio":
                L.append(f'    WinRadioButton {{ {geo} {vis} text: {m}.text; enabled: {m}.enabled; checked: {m}.checked; '
                         f'clicked => {{ DialogEvents.command({did}, {cid}, 0); }} }}')
            elif k == "group":
                L.append(f"    WinGroupFrame {{ {geo} {vis} caption: {m}.text; }}")
            elif k == "label":
                align = {1: "center", 2: "right"}.get(c["style"] & 0x3, "left")
                L.append(f"    WinLabel {{ {geo} {vis} text: {m}.text; color: {m}.enabled ? Win.text : Win.disabled-text; "
                         f"horizontal-alignment: {align}; vertical-alignment: top; wrap: word-wrap; }}")
            elif k == "etched":
                L.append(f"    Rectangle {{ {geo} {vis} border-width: 1px; border-color: Win.line; }}")
            elif k == "frame":
                L.append(f"    Rectangle {{ {geo} {vis} border-width: 1px; border-color: Win.frame; }}")
            elif k == "image":
                # SS_BITMAP with a bitmap resource we extracted: the picture
                # (centred at its size with SS_CENTERIMAGE / SS_REALSIZEIMAGE)
                bmp = os.path.join(ROOT, "app", "ui", "images", f"{c['text']}.png")
                if (c["style"] & 0x1F) == 0xE and os.path.exists(bmp):
                    L.append(f'    Image {{ {geo} {vis} source: @image-url("../images/{c["text"]}.png"); '
                             f'image-fit: contain; }}   // BITMAP {c["text"]}')
                else:
                    L.append(f"    Rectangle {{ {geo} {vis} }}   // STATIC image (style 0x{c['style']:X})")
            elif k == "edit":
                b = c["buddy"]
                if b is not None:
                    j = ctrls.index(b)
                    # UDS_ALIGNRIGHT / ALIGNLEFT put the up-down inside the
                    # buddy's width (Windows shrinks the edit); else it is beside it.
                    bw = 0 if b["style"] & (UDS_ALIGNRIGHT | UDS_ALIGNLEFT) else px_x(b["cx"])
                    n = f"{g}.c[{j}]"
                    # controlled (added by ui-synthed): a step only reports the value, the
                    # model keeps it (Dialog::SetPos), so the binding to it stays
                    L.append(f"    WinNumUpDown {{ x: {x}px; y: {y}px; width: {w + bw}px; height: {h}px; {vis} "
                             f"enabled: {m}.enabled; controlled: true; minimum: {n}.minimum; maximum: {n}.maximum; value: {n}.value; "
                             f"edited(v) => {{ DialogEvents.scroll({did}, {b['id']}, v); }} "
                             f"typed(v) => {{ DialogEvents.typed({did}, {b['id']}, v); }} "
                             f"typing-dropped => {{ DialogEvents.typing-dropped({did}, {b['id']}); }} }}")
                else:
                    ro = "true" if c["style"] & ES_READONLY else "false"
                    ok = (f"DialogEvents.command({did}, 1, 0);" if any(x["id"] == 1 for x in ctrls) else "")
                    L.append(f"    DlgEdit {{ {geo} {vis} text: {m}.text; read-only: {ro}; enabled: {m}.enabled; "
                             f"plain: {m}.plain-edit; "
                             f"edited(t) => {{ DialogEvents.text({did}, {cid}, t); DialogEvents.command({did}, {cid}, 768); }} "
                             f"commit(t) => {{ DialogEvents.text({did}, {cid}, t); DialogEvents.command({did}, {cid}, 512); }} "
                             f"revert => {{ DialogEvents.command({did}, {cid}, 33035); }} "
                             f"default-button => {{ {ok} }} }}")
            elif k == "combo":
                # The template's height includes the drop-down list.
                L.append(f"    WinComboBox {{ x: {x}px; y: {y}px; width: {w}px; height: 21px; {vis} model: {m}.items; "
                         f"current-index: {m}.index; "
                         f"selected(i) => {{ DialogEvents.select({did}, {cid}, i); DialogEvents.command({did}, {cid}, 1); }} }}")
            elif k == "list":
                L.append(f"    WinListBox {{ {geo} {vis} enabled: {m}.enabled; items: {m}.items; current: {m}.index; marker: {m}.marker; "
                         f"selected(i) => {{ DialogEvents.select({did}, {cid}, i); DialogEvents.command({did}, {cid}, 1); }} "
                         f"double-clicked(i) => {{ DialogEvents.command({did}, {cid}, 2); }} }}")
            elif k == "slider":
                L.append(f"    WinTrackBar {{ {geo} {vis} enabled: {m}.enabled; minimum: {m}.minimum; maximum: {m}.maximum; "
                         f"value: {m}.value; changed-value(v) => {{ DialogEvents.scroll({did}, {cid}, v); }} }}")
            elif k == "progress":
                L.append(f"    WinProgressBar {{ {geo} {vis} minimum: {m}.minimum; maximum: {m}.maximum; value: {m}.value; }}")
            elif k == "updown":
                # A free up-down (no buddy): an up-down of its own.
                L.append(f"    WinNumUpDown {{ {geo} {vis} enabled: {m}.enabled; controlled: true; minimum: {m}.minimum; maximum: {m}.maximum; "
                         f"value: {m}.value; edited(v) => {{ DialogEvents.scroll({did}, {cid}, v); }} "
                         f"typed(v) => {{ DialogEvents.typed({did}, {cid}, v); }} "
                         f"typing-dropped => {{ DialogEvents.typing-dropped({did}, {cid}); }} }}")
            else:
                # MED's own window class: drawn with GL by its port
                L.append(f'    GlArea {{ {geo} {vis} slot: {int(did) * 0x10000 + i}; }}   // {esc(c["class"])}')
            if cid in BALLOONS and k not in ("group", "etched", "frame", "image"):
                # over the control (a merged up-down's buddy covers both)
                tw = w
                if k == "edit" and c["buddy"] is not None and not (c["buddy"]["style"] & (UDS_ALIGNRIGHT | UDS_ALIGNLEFT)):
                    tw = w + px_x(c["buddy"]["cx"])
                th = 21 if k == "combo" else h
                L.append(f"    DlgTip {{ x: {x}px; y: {y}px; width: {tw}px; height: {th}px; {vis} tip: {m}.tip; }}")
        # The controls, in parts of at most PART_LINES elements: MSVC stops at
        # 128 nested blocks, and Slint's generated item_geometry is one
        # else-if per element of a component.
        controls = L[body_at:]
        del L[body_at:]
        size = f"    width: {px_x(d['cx'])}px;\n    height: {px_y(d['cy'])}px;"
        parts = [controls[j:j + PART_LINES] for j in range(0, len(controls), PART_LINES)]
        if len(parts) > 1:
            for n, part in enumerate(parts):
                L += [f"component {g}Part{n} inherits Rectangle {{", size] + part + ["}", ""]
            L += [f"export component {g}Body inherits Rectangle {{", size]
            L += [f"    {g}Part{n} {{ x: 0; y: 0; }}" for n in range(len(parts))]
        else:
            L += [f"export component {g}Body inherits Rectangle {{", size] + controls
        L += ["}", "",
              f"export component {g}Window inherits WinDialog {{",
              f"    title: {g}.title;",
              f"    modal: {g}.modal;",
              f"    client-width: {px_x(d['cx'])}px;",
              f"    client-height: {px_y(d['cy'])}px;",
              f"    close => {{ DialogEvents.command({did}, 2, 0); }}",
              f"    cancelled => {{ DialogEvents.command({did}, 2, 0); }}",
              f"    help => {{ DialogEvents.help({did}); }}"]
        if any(c["id"] == 1 for c in ctrls):
            L.append(f"    accepted => {{ DialogEvents.command({did}, 1, 0); }}")
        L += [f"    {g}Body {{ x: 0; y: 0; }}", "}", ""]
    L.append("// Every dialog, shown while its global's shown is set (over the window).")
    L.append("export component DialogLayer inherits Rectangle {")
    for did in windows:
        L.append(f"    if D{did}.shown: D{did}Window {{ x: 0; y: 0; width: root.width; height: root.height; }}")
    L.append("}")
    L.append("")
    return "\n".join(L), windows


def gen_cpp(windows):
    h = HEADER + """//
// MED's dialogs as generated in app/ui/generated/dialogs.slint: each one's
// control ids in model order (the index of a control in D<id>.c), its size,
// and access to its global (shown, title, the control model).
#pragma once

#include "main.h"   // generated from ui/main.slint

#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace generated {

struct DialogTemplate {
    int id;                    // MED's DIALOG resource id
    const char* caption;
    int width, height;         // client size, px
    const int* controls;       // control ids in model order
    const uint8_t* kinds;      // DlgKind per control
    const char* const* texts;  // the template's text per control
    const uint32_t* styles;    // Win32 style per control
    const char* const* classes;// the window class per control
    size_t count;
};

enum class DlgKind : uint8_t { Button, Check, Radio, Group, Label, Etched, Frame, Image, Edit, Combo, List, Slider,
                               Progress, UpDown, Custom };

// nullptr for an id MED.exe has no dialog for (or one not ported).
const DialogTemplate* FindDialog(int id);
std::span<const int> DialogIds();

// The dialog's global: its model, shown flag and title.
void SetDialogModel(const MainWindow& ui, int id, std::shared_ptr<slint::Model<DlgCtrl>> model);
void SetDialogShown(const MainWindow& ui, int id, bool shown);
bool DialogShown(const MainWindow& ui, int id);
void SetDialogTitle(const MainWindow& ui, int id, const std::string& title);
void SetDialogModal(const MainWindow& ui, int id, bool modal);

// The GL slot of the control at this model index (glarea.slint).
constexpr int CustomSlot(int dialogId, int index) { return dialogId * 0x10000 + index; }

} // namespace generated
"""
    kinds = ["button", "check", "radio", "group", "label", "etched", "frame", "image", "edit", "combo", "list",
             "slider", "progress", "updown", "custom"]
    L = [HEADER, '#include "generated/Dialogs.h"', "", "#include <algorithm>", "", "namespace generated {", "",
         "namespace {", ""]
    for did in windows:
        d = RES["dialogs"][did]
        ctrls = plan(d)
        L.append(f"const int kCtl{did}[] = {{{', '.join(str(c['id']) for c in ctrls) or '0'}}};")
        L.append(f"const uint8_t kKind{did}[] = {{{', '.join(str(kinds.index(c['kind'])) for c in ctrls) or '0'}}};")
        L.append(f"const char* const kText{did}[] = {{{', '.join(chr(34) + esc(label(c['text'])) + chr(34) for c in ctrls) or 'nullptr'}}};")
        L.append(f"const uint32_t kStyle{did}[] = {{{', '.join(hex(c['style']) for c in ctrls) or '0'}}};")
        L.append(f"const char* const kClass{did}[] = {{{', '.join(chr(34) + esc(c['class']) + chr(34) for c in ctrls) or 'nullptr'}}};")
    L.append("")
    L.append("const DialogTemplate kDialogs[] = {")
    for did in windows:
        d = RES["dialogs"][did]
        n = len(plan(d))
        L.append(f'    {{{did}, "{esc(d["caption"])}", {px_x(d["cx"])}, {px_y(d["cy"])}, kCtl{did}, kKind{did}, '
                 f"kText{did}, kStyle{did}, kClass{did}, {n}}},")
    L.append("};")
    L.append("")
    L.append("const int kDialogIds[] = {" + ", ".join(windows) + "};")
    L += ["", "} // namespace", "",
          "const DialogTemplate* FindDialog(int id)", "{",
          "    for (const DialogTemplate& t : kDialogs)", "        if (t.id == id)", "            return &t;",
          "    return nullptr;", "}", "",
          "std::span<const int> DialogIds() { return kDialogIds; }", ""]

    def switch(name, args, body):
        L.append(f"{name}")
        L.append("{")
        L.append("    switch (id) {")
        for did in windows:
            L.append(f"    case {did}: {body.format(g='D' + did)}")
        L.append("    default: break;")
        L.append("    }")
        if "bool" in name.split()[0]:
            L.append("    return false;")
        L.append("}")
        L.append("")
    switch("void SetDialogModel(const MainWindow& ui, int id, std::shared_ptr<slint::Model<DlgCtrl>> model)", "",
           "ui.global<{g}>().set_c(model); break;")
    switch("void SetDialogShown(const MainWindow& ui, int id, bool shown)", "",
           "ui.global<{g}>().set_shown(shown); break;")
    switch("bool DialogShown(const MainWindow& ui, int id)", "",
           "return ui.global<{g}>().get_shown();")
    switch("void SetDialogTitle(const MainWindow& ui, int id, const std::string& title)", "",
           "ui.global<{g}>().set_title(slint::SharedString(title)); break;")
    switch("void SetDialogModal(const MainWindow& ui, int id, bool modal)", "",
           "ui.global<{g}>().set_modal(modal); break;")
    L += ["} // namespace generated", ""]
    return h, "\n".join(L)


EXPORT_BEGIN = "// <generated dialog exports: tools/gen_dialogs.py>"
EXPORT_END = "// </generated dialog exports>"


def splice_exports(windows):
    """main.slint re-exports the dialogs' globals so C++ can reach them."""
    path = os.path.join(ROOT, "app", "ui", "main.slint")
    src = open(path, encoding="utf-8").read()
    names = ["DlgCtrl", "DialogEvents", "DialogLayer"] + [f"D{d}" for d in windows]
    bodies = [f"D{d}Body" for d in windows]
    lines = [EXPORT_BEGIN, "import { " + ", ".join(names + bodies) + ' } from "generated/dialogs.slint";',
             "export { " + ", ".join(n for n in names if n != "DialogLayer") + " }", EXPORT_END]
    a, b = src.index(EXPORT_BEGIN), src.index(EXPORT_END) + len(EXPORT_END)
    write(path, src[:a] + "\n".join(lines) + src[b:])


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="\n", encoding="utf-8") as f:
        f.write(text)


def gen_help():
    h = HEADER + """//
// MED.exe's help data (tools/extract_help.py -> analysis/resources/en/help.json).
#pragma once

#include <span>

namespace generated {

struct IdText {
    int id;
    const char* text;   // UTF-8
};
struct CtrlHelp {
    int id;
    int statusString;   // the status bar text (loadStr id)
    int nameString;     // the name (0: statusString's)
};

// OctaMEDApp::loadBalloonTexts (0x4B72A0): RCDATA 700 and 701, by control id.
std::span<const IdText> BalloonTexts();
// OctaMEDApp::loadHelpTopics (0x4B7550): table 0xD5A6A8, by dialog id.
std::span<const IdText> HelpTopics();
// g_ctrlHelpTable (0xD590F0): setStatusHelpForId / lookupCtrlNameTable.
std::span<const CtrlHelp> CommandHelp();

} // namespace generated
"""
    def cstr(t):
        return '"' + t.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\r", "\\r").replace("\t", "\\t") + '"'
    L = [HEADER, '#include "generated/HelpData.h"', "", "namespace generated {", "", "namespace {", "",
         "const IdText kBalloons[] = {"]
    for k, v in sorted(HELP["balloons"].items(), key=lambda kv: int(kv[0])):
        L.append(f"    {{{k}, {cstr(v)}}},")
    L += ["};", "", "const IdText kTopics[] = {"]
    for k, v in sorted(HELP["helpTopics"].items(), key=lambda kv: int(kv[0])):
        L.append(f"    {{{k}, {cstr(v)}}},")
    L += ["};", "", "const CtrlHelp kCtrlHelp[] = {"]
    for a, b, c in HELP["ctrlHelp"]:
        L.append(f"    {{{a}, {b}, {c}}},")
    L += ["};", "", "} // namespace", "",
          "std::span<const IdText> BalloonTexts() { return kBalloons; }",
          "std::span<const IdText> HelpTopics() { return kTopics; }",
          "std::span<const CtrlHelp> CommandHelp() { return kCtrlHelp; }", "",
          "} // namespace generated", ""]
    return h, "\n".join(L)


def main():
    hh, hc = gen_help()
    write(os.path.join(CPP_OUT, "HelpData.h"), hh)
    write(os.path.join(CPP_OUT, "HelpData.cpp"), hc)
    slint, windows = gen_slint()
    write(os.path.join(UI_OUT, "dialogs.slint"), slint)
    h, cpp = gen_cpp(windows)
    write(os.path.join(CPP_OUT, "Dialogs.h"), h)
    write(os.path.join(CPP_OUT, "Dialogs.cpp"), cpp)
    splice_exports(windows)
    print(len(windows), "dialogs")


if __name__ == "__main__":
    main()
