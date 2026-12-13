#include "synthed/SynthEdDlg.h"

#include "App.h"
#include "Commands.h"
#include "FileDialogs.h"
#include "dialogs/MessageBox.h"
#include "generated/Commands.h"
#include "synthed/SynthEdStretchDlg.h"
#include "synthed/SynthEdVolDlg.h"
#include "synthed/SynthProgCtrl.h"
#include "synthed/SynthWaveCtrl.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Errors.h>
#include <med/Host.h>
#include <med/Song.h>
#include <med/SynthSound.h>
#include <med/Waveform.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace synthed {

namespace {

constexpr int kDialogId = 142;
constexpr int kWave = 1240, kScratch = 1241, kProg = 1280;

// ---- the editor's globals (MED's statics) -------------------------------------
med::SynthSound* g_synthEdSound = nullptr;       // DC8AEC the sound being edited
med::SynthWave g_synthScratchWave{128, {}};      // D582D0 the right-hand wave (and the clipboard)
med::SynthWave g_synthUndoWave{128, {}};         // D583D8
int g_synthUndoWhich = 0;                        // DC8AE8 0 none, 1 the sound's wave, 2 the scratch wave
int g_synthMorphFromIndex = 0;                   // DC8AE4 set Morphing Start (-1 none)
med::SynthWave* g_synthEdActiveWave = nullptr;   // DC8AF8 the wave of the active view
bool g_synthEdIsHybrid = false;                  // DC8AFC wave 0 is the instrument's sample
SynthEdDlg* hDlg = nullptr;                      // DC8AF0
int nIDDlgItem = 0;                              // DC8AF4 the active view: 1240, 1241 (0 none)
int g_shownInstr = 0;                            // (port) the instrument of the last 0x500

// 0x4A4F20's list for DialogManager::refreshControls.
const int kRefreshList[] = {1266, 1267, 1248, 1261, 1273, 1275, 1281, 0};

// The CtrlDesc table's edits with their up-downs (type 5 / 6 + type 8),
// and their min / max.
struct EditDesc {
    int edit, spin, min, max;
};
const EditDesc kEdits[] = {
    {1266, 1269, 0, 127},    // selection start (4A3350 / 4A3390)
    {1267, 1268, 0, 127},    // selection end (4A33C0 / 4A3400)
    {1248, 1249, 0, 0x3F},   // wave number, hex (4A3430 / 4A5C40)
    {1261, 1264, 2, 128},    // wave length (4A3460 / 4A3480), up-down steps of 2 (UDM_SETACCEL)
    {1273, 1274, 1, 15},     // volume speed (4A34D0 / 4A3500)
    {1275, 1276, 1, 15},     // waveform speed (4A3520 / 4A3550)
};

const EditDesc* EditFor(int id)
{
    for (const EditDesc& e : kEdits)
        if (e.edit == id || e.spin == id)
            return &e;
    return nullptr;
}

const SynthEdUi& Ui() { return (*TheApp().ui)->global<SynthEdUi>(); }

med::Song* Song() { return med::app().curSong.get(); }

// MED's dialog procedure reported an OM_Error a handler threw.
void Report(const med::OM_Error& e)
{
    if (e.showsMessage())
        ui::MessageBox(e.message(), med::loadStr(e.captionId()), ui::MB_OK | ui::MB_ICONEXCLAMATION);
}

template <typename F>
void Guarded(F&& f)
{
    try {
        f();
    } catch (const med::OM_Error& e) {
        Report(e);
    }
}

// MSVC's rand() / srand() (0x4DAFF3 / 0x4DAFE1), for genNoise.
uint32_t g_holdrand = 1;
void Srand(uint32_t seed) { g_holdrand = seed; }
int Rand()
{
    g_holdrand = g_holdrand * 214013u + 2531011u;
    return int((g_holdrand >> 16) & 0x7FFF);
}

// MED's '&' mnemonics out of a menu title.
std::string MenuTitle(const char* t)
{
    std::string out;
    for (const char* p = t; p && *p; p++)
        if (*p != '&')
            out += *p;
    return out;
}

// FileReq::setFileNameSanitized (0x461230): characters a file name can't
// have become '_'.
std::string Sanitized(const std::string& name)
{
    std::string out = name;
    for (char& c : out)
        if (std::strchr("\\/:*?\"<>|", c) || uint8_t(c) < 0x20)
            c = '_';
    return out;
}

} // namespace

// ---- construction / the window ------------------------------------------------

// 0x4A7620: MDialog(142), modeless; the classes are registered at start-up.
SynthEdDlg::SynthEdDlg() : ui::Dialog(kDialogId)
{
    g_synthEdSound = nullptr;
    SetModal(false);
}

// 0x4A76A0
SynthEdDlg::~SynthEdDlg()
{
    onDestroyCleanup();
}

SynthEdDlg* SynthEdDlg::Current()
{
    return ui::OpenDialogAs<SynthEdDlg>(kDialogId);
}

// 0x448500 cmd_openSynthEditor: MDialog::show (an open editor is only
// brought to the front), then 0x500 for the current instrument.
void SynthEdDlg::Open()
{
    if (Current())
        return;
    auto dlg = std::make_unique<SynthEdDlg>();
    SynthEdDlg* d = dlg.get();
    d->onClosed = [](int) {
        Ui().set_shown(false);
        Ui().set_sub_dialog(0);
    };
    Ui().set_shown(true);
    ui::Dialog::Embed(std::move(dlg));
    med::Song* song = Song();
    d->OnUserMessage(0x500, 0, song ? song->curInstrument : 0);
}

// 0x4A31D0 (WM_DESTROY): the song no longer has an editor (Song+10380).
void SynthEdDlg::onDestroyCleanup()
{
    hDlg = nullptr;
    g_synthEdSound = nullptr;
    g_synthEdActiveWave = nullptr;
    nIDDlgItem = 0;
}

// MDialog::onCommand's IDOK / IDCANCEL, and close_4A36C0 (File > Exit):
// the program tables are taken first, as the focus leaving them did.
void SynthEdDlg::close(int result)
{
    if (SynthProgCtrl* p = progCtrl(); p && p->HasFocus())
        OnUserMessage(0x507, kProg, 0);
    for (int id : {144, 145})   // the volume / stretch dialogs over it
        if (ui::Dialog* d = ui::OpenDialog(id))
            d->End(ui::IDCANCEL);
    End(result);
}

// 0x4A5300 (WM_INITDIALOG)
void SynthEdDlg::OnInit()
{
    hDlg = this;
    if (Song()) {
        // Song+10380 = hDlg: the song's 0x500 come through ui::OnInstrMsg now
        med::debugTrace("DrawWF %d\n", 1);
        if (SynthWaveCtrl* w = waveCtrl(kScratch)) {
            med::debugTrace("Wave2\n");
            w->SetWave(&g_synthScratchWave);
        }
    }
    // 1264's UDM_SETACCEL (steps of 2) is in OnScroll
    if (SynthWaveCtrl* w = waveCtrl(kWave))
        w->SetWindowText("Bingo!");
    // MDialog::initControls: the up-downs' ranges, every control's value
    refreshAll();
}

// ---- the CtrlDesc table -----------------------------------------------------------

namespace {

// The table's getters: the value, and whether the control is enabled.
int GetValue(int id, bool* ok)
{
    switch (id) {
    case 1266:   // 0x4A3350
    case 1267: { // 0x4A33C0
        *ok = g_synthEdSound != nullptr;
        if (!*ok)
            return 0;
        int start = 0, end = 0;
        if (hDlg)
            if (SynthWaveCtrl* w = hDlg->Custom<SynthWaveCtrl>(nIDDlgItem))
                w->GetRange(&start, &end);
        return id == 1266 ? start : end;
    }
    case 1248:   // 0x4A3430
        *ok = g_synthEdSound != nullptr;
        return *ok ? g_synthEdSound->currentWave : 0;
    case 1261:   // 0x4A3460
        *ok = g_synthEdActiveWave != nullptr;
        return *ok ? g_synthEdActiveWave->length : 0;
    case 1273:   // 0x4A34D0
        *ok = g_synthEdSound != nullptr;
        return *ok ? g_synthEdSound->volSpeed : 0;
    case 1275:   // 0x4A3520
        *ok = g_synthEdSound != nullptr;
        return *ok ? g_synthEdSound->wfSpeed : 0;
    default:
        *ok = true;
        return 0;
    }
}

} // namespace

// loc_44EEB0 for one of the dialog's controls: the getter's value into the
// control (setWindowTextUnsigned / Hex2 ...), enabled as the getter says.
void SynthEdDlg::RefreshControl(int id)
{
    if (const EditDesc* e = EditFor(id)) {
        bool ok = true;
        const int v = GetValue(e->edit, &ok);
        Enable(e->edit, ok);
        Enable(e->spin, ok);
        if (e->edit == 1248) {
            char s[8];
            std::snprintf(s, sizeof s, "%02X", unsigned(v) & 0xFF);
            SetText(e->edit, s);
        } else {
            SetInt(e->edit, v);
        }
        SetRange(e->spin, e->min, e->max);
        SetPos(e->spin, v);
        return;
    }
    switch (id) {
    case 1281: {   // 0x4A5CC0: "/ nn", the number of waves (hex)
        const bool ok = g_synthEdSound != nullptr;
        Enable(1281, ok);
        if (ok) {
            char s[16];
            std::snprintf(s, sizeof s, "/ %02lx", static_cast<unsigned long>(g_synthEdSound->waves.size()));
            SetText(1281, s);
        } else {
            SetText(1281, "");
        }
        break;
    }
    case 1265:   // "Mix": MED.cfg 2100
        Check(1265, med::Config::getValue(2100) != 0);
        break;
    case 1270:
    case 1271:
    case 1272:   // draw mode: MED.cfg 2101
        CheckRadio(1270, 1272, 1270 + med::Config::getValue(2101));
        break;
    default:
        break;
    }
}

// 0x451F50 DialogManager::refreshControls
void SynthEdDlg::refreshControls(const int* ids)
{
    for (; *ids; ++ids)
        RefreshControl(*ids);
}

void SynthEdDlg::refreshAll()
{
    for (const EditDesc& e : kEdits)
        RefreshControl(e.edit);
    for (int id : {1281, 1265, 1270})
        RefreshControl(id);
}

// The table's setters.
void SynthEdDlg::setValue(int id, int v)
{
    switch (id) {
    case 1266:   // 0x4A3390
        if (SynthWaveCtrl* w = waveCtrl(nIDDlgItem))
            w->SetRange(v, -1);
        break;
    case 1267:   // 0x4A3400
        if (SynthWaveCtrl* w = waveCtrl(nIDDlgItem))
            w->SetRange(-1, v);
        break;
    case 1248:   // 0x4A5C40
        if (!setCurrentWaveIndex(v))
            RefreshControl(1248);
        break;
    case 1261:   // 0x4A3480
        if (g_synthEdActiveWave) {
            if (unsigned(v - 2) <= 126u)
                g_synthEdActiveWave->length = v;
            if (SynthWaveCtrl* w = waveCtrl(kWave + (g_synthEdActiveWave == &g_synthScratchWave)))
                w->SetWave(g_synthEdActiveWave);
        }
        break;
    case 1273:   // 0x4A3500
        if (g_synthEdSound)
            g_synthEdSound->volSpeed = v;
        break;
    case 1275:   // 0x4A3550
        if (g_synthEdSound)
            g_synthEdSound->wfSpeed = v;
        break;
    default:
        break;
    }
}

// 0x4A5C40: a wave number past the last one is refused (MED threw, and
// the DialogManager put the old value back).
bool SynthEdDlg::setCurrentWaveIndex(int index)
{
    if (!g_synthEdSound || index >= int(g_synthEdSound->waves.size()))
        return false;
    g_synthEdSound->currentWave = index;
    if (hDlg) {
        hDlg->SetPos(1249, index);   // DialogManager::setSpinPos
        hDlg->OnUserMessage(0x505, 0, 0);
    }
    return true;
}

// DialogManager::handleScroll (0x4522D0): an up-down's new position goes to
// its buddy's setter. The up-downs are UDS_SETBUDDYINT: they step from the
// buddy's value (1264 by 2, its UDM_SETACCEL in 0x4A5300).
void SynthEdDlg::OnScroll(int id, int pos)
{
    const EditDesc* e = EditFor(id);
    if (!e || e->spin != id)
        return;
    Guarded([&] {
        bool ok = true;
        const int old = GetValue(e->edit, &ok);
        if (!ok) {
            RefreshControl(e->edit);
            return;
        }
        int v = pos;
        if (id == 1264)
            v = old + 2 * (pos - old);
        v = std::clamp(v, e->min, e->max);
        setValue(e->edit, v);
        RefreshControl(e->edit);
    });
}

// 0x4A7CB0, with MDialog::onCommand (0x4526F0) and the DialogManager's
// handling of the CtrlDesc table (0x452080) for the other ids.
void SynthEdDlg::OnCommand(int id, int code)
{
    if (id >= 40186 && id <= 40201) {
        MenuCommand(id);
        return;
    }
    if (id == ui::IDOK || id == ui::IDCANCEL) {
        if (code == ui::BN_CLICKED)
            close(id);
        return;
    }
    if (code >= 2)
        return;
    Guarded([&] {
        switch (id) {
        case 1242: copyToWave(); break;
        case 1243: copyToScratch(); break;
        case 1244: exchangeWaves(); break;
        case 1245: mixWaves(); break;
        case 1246: addWaves(); break;
        case 1247: undoWave(); break;
        case 1250: appendWave(); break;
        case 1251: insertWave(); break;
        case 1252: deleteCurrentWave(); break;
        case 1253: deleteLastWave(); break;
        case 1254: selectAll(); break;
        case 1255: copyOrCutWaveRange(true); break;    // 0x4A57C0
        case 1256: copyOrCutWaveRange(false); break;   // 0x4A57D0
        case 1257: pasteWaveRange(); break;
        case 1258: clearWaveRange(); break;
        case 1259: doubleFrequency(); break;
        case 1260: reverseWaveRange(); break;
        case 1262: deleteWaveSample(); break;
        case 1263: insertWaveSample(); break;
        case 1277:   // 0x4A32F0 "Ins": VK_RETURN to the program list
            if (SynthProgCtrl* p = progCtrl())
                p->VirtualKeyDown(0x0D);
            break;
        case 1278:   // 0x4A3310 "Del": VK_DELETE
            if (SynthProgCtrl* p = progCtrl())
                p->VirtualKeyDown(0x2E);
            break;
        case 1279:   // 0x4A3330 "Transf": 0x502
            if (SynthProgCtrl* p = progCtrl())
                p->FillGap();
            break;
        case 1265: {   // check box bound to MED.cfg 2100 (0x44F6E0: Config::set quiet)
            // the check box toggled itself; the model has the old state
            const bool on = !Checked(1265);
            Check(1265, on);
            med::Config::set(2100, on ? 1 : 0, true);
            break;
        }
        case 1270:
        case 1271:
        case 1272:   // radio group bound to MED.cfg 2101
            CheckRadio(1270, 1272, id);
            med::Config::set(2101, id - 1270, true);
            break;
        default:
            break;
        }
    });
}

// ---- the menu -------------------------------------------------------------------

// 0x4A3700
bool SynthEdDlg::MenuEnabled(int id)
{
    switch (id) {
    case 40186:
    case 40187:
    case 40188:
    case 40201:
        return true;
    default:
        return g_synthEdActiveWave != nullptr;
    }
}

void SynthEdDlg::ShowMenu(int index, float x, float y)
{
    const auto menu = generated::Menu(generated::MenuId::SynthEditor);
    if (index < 0 || size_t(index) >= menu.size())
        return;
    const generated::MenuNode& popup = menu[size_t(index)];
    std::vector<ui::MenuItem> items = ui::MenuItems({popup.children, popup.count});
    for (ui::MenuItem& m : items)   // WM_INITMENU
        if (!m.separator)
            m.enabled = MenuEnabled(m.id);
    ui::PopupMenu(items, x, y, [](int id) {
        if (SynthEdDlg* d = Current())
            d->MenuCommand(id);
    });
}

// The menu cases of 0x4A7CB0.
void SynthEdDlg::MenuCommand(int id)
{
    Guarded([&] {
        switch (id) {
        case 40186: newSynthSound(); break;
        case 40187: loadSynthSound(); break;
        case 40188: saveSynthSound(); break;
        case 40190: genSine(); break;
        case 40191: genTriangle(); break;
        case 40192: genSquare(); break;
        case 40193: genSawUp(); break;
        case 40194: genSawDown(); break;
        case 40195: genNoise(); break;
        case 40196: clearWave(); break;
        case 40197: openVolumeDlg(); break;
        case 40198: openStretchDlg(); break;
        case 40199: rememberWaveIndex(); break;
        case 40200: morphWaves(); break;
        case 40201: close(ui::IDOK); break;   // 0x4A36C0 MDialog::closeIfOpen
        default: break;
        }
    });
}

// ---- 0x4A4F20 ---------------------------------------------------------------------

bool SynthEdDlg::OnUserMessage(uint32_t msg, int ctrlId, intptr_t lParam)
{
    auto activate = [this] {
        // LABEL_21: the sound's wave view is the active one when there is a
        // wave to show, else the scratch wave's
        nIDDlgItem = g_synthEdSound ? kScratch - int(hasCurrentWave()) : 0;
        g_synthEdActiveWave = waveForCtrl(nIDDlgItem);
        if (nIDDlgItem) {
            if (SynthWaveCtrl* w = waveCtrl(nIDDlgItem))
                w->SetActive(true);
            if (SynthWaveCtrl* w = waveCtrl(nIDDlgItem == kWave ? kScratch : kWave))
                w->SetActive(false);
        }
        refreshControls(kRefreshList);
        drawWaveCtrl(0);
    };

    switch (msg) {
    case 0x500: {   // show the synth sound of instrument lParam
        const unsigned instr = unsigned(lParam);
        med::debugTrace("Synth edit show-sound for instrument number %d\n", int(lParam));
        med::SynthSound* old = g_synthEdSound;
        med::SynthSound* now = nullptr;
        g_synthEdSound = nullptr;
        g_shownInstr = int(lParam);
        if (med::Song* song = Song()) {
            if (med::Instrument* inst = song->instrument(instr)) {
                if (inst->type == med::InstrumentType::Synth) {
                    g_synthEdSound = inst->synth.get();
                    if (g_synthEdSound)
                        g_synthEdSound->dump();
                    const med::Sample* s = song->samples[instr].get();
                    g_synthEdIsHybrid = s && s->length() != 0;
                    now = g_synthEdSound;
                }
            }
        }
        // another sound: the undo and the morph start no longer apply
        if (!(old == now && now)) {
            g_synthUndoWhich = 0;
            g_synthMorphFromIndex = -1;
        }
        if (SynthProgCtrl* p = progCtrl()) {
            if (now)
                p->SetVolTable(now->volTableLen, now->volTable.data());
            else
                p->SetVolTable(0, nullptr);
            if (g_synthEdSound)
                p->SetWfTable(g_synthEdSound->wfTableLen, g_synthEdSound->wfTable.data());
            else
                p->SetWfTable(0, nullptr);
        }
        activate();
        return true;
    }
    case 0x501:   // a sample drawn: lParam = sample | index << 16
        if (med::SynthWave* w = waveForCtrl(ctrlId)) {
            const unsigned i = unsigned(lParam >> 16) & 0xFFFF;
            if (i < 128)
                w->data[i] = int16_t(lParam & 0xFF00);
        }
        return true;
    case 0x502: {   // a line drawn: the view's copy into the wave
        med::SynthWave* w = waveForCtrl(ctrlId);
        if (SynthWaveCtrl* c = waveCtrl(ctrlId))
            c->GetWave(w);
        return true;
    }
    case 0x503:   // the range changed
        refreshControls(kRefreshList);
        return true;
    case 0x504:   // a view was clicked: it becomes the active one
        nIDDlgItem = ctrlId;
        if (SynthWaveCtrl* w = waveCtrl(ctrlId == kWave ? kScratch : kWave))
            w->SetActive(false);
        g_synthEdActiveWave = waveForCtrl(nIDDlgItem);
        refreshControls(kRefreshList);
        return true;
    case 0x505:   // refresh
        activate();
        return true;
    case 0x506:   // an edit begins: undo copy
        if (ctrlId == kWave)
            saveUndoWave(0);
        else if (ctrlId == kScratch)
            saveUndoWave(1);
        return true;
    case 0x507:   // the program list lost the focus: its tables into the sound
        if (g_synthEdSound) {
            std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
            if (SynthProgCtrl* p = progCtrl()) {
                int len = 0;
                const uint8_t* t = nullptr;
                p->GetVolTable(&len, &t);
                std::memcpy(g_synthEdSound->volTable.data(), t, size_t(std::clamp(len, 0, 128)));
                g_synthEdSound->volTableLen = len;
                p->GetWfTable(&len, &t);
                std::memcpy(g_synthEdSound->wfTable.data(), t, size_t(std::clamp(len, 0, 128)));
                g_synthEdSound->wfTableLen = len;
            }
        }
        return true;
    default:
        return false;
    }
}

// ---- helpers on MED's globals -----------------------------------------------------

SynthWaveCtrl* SynthEdDlg::waveCtrl(int id)
{
    return hDlg ? hDlg->Custom<SynthWaveCtrl>(id) : nullptr;
}

SynthProgCtrl* SynthEdDlg::progCtrl()
{
    return hDlg ? hDlg->Custom<SynthProgCtrl>(kProg) : nullptr;
}

// 0x4A36E0 Tools > set Morphing Start
void SynthEdDlg::rememberWaveIndex()
{
    if (g_synthEdSound)
        g_synthMorphFromIndex = g_synthEdSound->currentWave;
}

// 0x4A4D30: wave 0 of a hybrid sound is its sample, not a wave to edit.
bool SynthEdDlg::hasCurrentWave()
{
    if (!g_synthEdSound)
        return false;
    const uint32_t cur = uint32_t(g_synthEdSound->currentWave);
    return cur < g_synthEdSound->waves.size() && (cur || !g_synthEdIsHybrid);
}

// 0x4A4D80: the sound's wave (0) or the scratch wave (1) into its view.
void SynthEdDlg::drawWaveCtrl(int which)
{
    med::debugTrace("DrawWF %d\n", which);
    SynthWaveCtrl* ctrl = waveCtrl(which ? kScratch : kWave);
    if (!ctrl)
        return;
    if (which) {
        med::debugTrace("Wave2\n");
        ctrl->SetWave(&g_synthScratchWave);
        return;
    }
    if (g_synthEdSound) {
        ctrl->SetWindowText(g_synthEdIsHybrid ? "Hybrid" : "No wave!");
        if (hasCurrentWave()) {
            med::debugTrace("We have a wave\n");
            ctrl->SetWave(g_synthEdSound->getCurrentWave());
        } else {
            med::debugTrace("No wave to show\n");
            ctrl->SetWave(nullptr);
        }
    } else {
        med::debugTrace("No synth sound\n");
        ctrl->SetWindowText("No synth sound");
        ctrl->SetWave(nullptr);
    }
}

// 0x4A4E80
med::SynthWave* SynthEdDlg::waveForCtrl(int ctrlId)
{
    if (ctrlId == kScratch)
        return &g_synthScratchWave;
    if (ctrlId == kWave && hasCurrentWave())
        return g_synthEdSound->getCurrentWave();
    return nullptr;
}

// 0x4A4EB0: one level of undo, of the sound's wave (0) or the scratch wave (1).
void SynthEdDlg::saveUndoWave(int which)
{
    med::SynthWave* w = nullptr;
    if (which)
        w = &g_synthScratchWave;
    else if (hasCurrentWave())
        w = g_synthEdSound->getCurrentWave();
    if (!w)
        return;
    if (w != &g_synthUndoWave) {
        g_synthUndoWave.length = w->length;
        std::memcpy(g_synthUndoWave.data.data(), w->data.data(), size_t(2 * std::clamp(w->length, 0, 128)));
    }
    g_synthUndoWhich = which + 1;
}

// ---- the buttons ------------------------------------------------------------------

// 0x4A53B0 "< Copy": the scratch wave into the sound's wave.
void SynthEdDlg::copyToWave()
{
    if (!hasCurrentWave())
        return;
    med::SynthWave* w = g_synthEdSound->getCurrentWave();
    if (!w)
        return;
    saveUndoWave(0);
    if (w != &g_synthScratchWave) {
        w->length = g_synthScratchWave.length;
        std::memcpy(w->data.data(), g_synthScratchWave.data.data(),
                    size_t(2 * std::clamp(g_synthScratchWave.length, 0, 128)));
    }
    drawWaveCtrl(0);
}

// 0x4A5400 "Copy >": the sound's wave into the scratch wave.
void SynthEdDlg::copyToScratch()
{
    if (!hasCurrentWave())
        return;
    med::SynthWave* w = g_synthEdSound->getCurrentWave();
    if (!w)
        return;
    saveUndoWave(1);
    if (w != &g_synthScratchWave) {
        g_synthScratchWave.length = w->length;
        std::memcpy(g_synthScratchWave.data.data(), w->data.data(), size_t(2 * std::clamp(w->length, 0, 128)));
    }
    med::debugTrace("DrawWF %d\n", 1);
    if (SynthWaveCtrl* c = waveCtrl(kScratch)) {
        med::debugTrace("Wave2\n");
        c->SetWave(&g_synthScratchWave);
    }
}

// 0x4A54A0 "< Exchange >"
void SynthEdDlg::exchangeWaves()
{
    if (!hasCurrentWave())
        return;
    med::SynthWave* w = g_synthEdSound->getCurrentWave();
    if (!w)
        return;
    med::swap(g_synthScratchWave, *w);
    drawWaveCtrl(0);
    med::debugTrace("DrawWF %d\n", 1);
    if (SynthWaveCtrl* c = waveCtrl(kScratch)) {
        med::debugTrace("Wave2\n");
        c->SetWave(&g_synthScratchWave);
    }
}

// 0x4A5520 "< Mix": the sound's wave becomes the average of the two (over
// the shorter length).
void SynthEdDlg::mixWaves()
{
    if (!hasCurrentWave())
        return;
    med::SynthWave* w = g_synthEdSound->getCurrentWave();
    if (!w)
        return;
    saveUndoWave(0);
    for (uint32_t i = 0; i < uint32_t(std::min(w->length, g_synthScratchWave.length)) && i < 128; i++) {
        const int sum = int(w->data[i]) + int(g_synthScratchWave.data[i]);
        w->data[i] = int16_t((sum / 2) & int(0xFFFFFF00));
    }
    drawWaveCtrl(0);
}

// 0x4A5590 "< Add": the sum, wrapping at 16 bits.
void SynthEdDlg::addWaves()
{
    if (!hasCurrentWave())
        return;
    med::SynthWave* w = g_synthEdSound->getCurrentWave();
    if (!w)
        return;
    saveUndoWave(0);
    for (uint32_t i = 0; i < uint32_t(std::min(w->length, g_synthScratchWave.length)) && i < 128; i++)
        w->data[i] = int16_t(uint16_t(uint16_t(g_synthScratchWave.data[i]) + uint16_t(w->data[i])) & 0xFF00);
    drawWaveCtrl(0);
}

// 0x4A5600 "Undo": exchanges the undo copy with the wave it was taken
// from, so Undo again redoes.
void SynthEdDlg::undoWave()
{
    if (!g_synthUndoWhich)
        return;
    const int id = kWave + (g_synthUndoWhich != 1);
    med::SynthWave* w = nullptr;
    if (id == kScratch)
        w = &g_synthScratchWave;
    else if (id == kWave && hasCurrentWave())
        w = g_synthEdSound->getCurrentWave();
    if (!w)
        return;   // (MED swapped with a null wave)
    med::swap(g_synthUndoWave, *w);
    drawWaveCtrl(g_synthUndoWhich - 1);
}

// 0x4A32C0 "All": the whole wave selected.
void SynthEdDlg::selectAll()
{
    if (nIDDlgItem)
        if (SynthWaveCtrl* w = waveCtrl(nIDDlgItem))
            w->SetRange(0, 0x7F);
}

// 0x4A5670 "Cut" / "Copy": the selected range of the sound's wave into the
// scratch wave (Cut closes the gap). Cut zeroes from the old end of the
// range, not from the new end of the wave, as MED did.
void SynthEdDlg::copyOrCutWaveRange(bool cut)
{
    med::SynthWave* w = hasCurrentWave() ? g_synthEdSound->getCurrentWave() : nullptr;
    if (nIDDlgItem != kWave || !w)
        return;
    int start = 0, end = 0;
    if (SynthWaveCtrl* c = waveCtrl(kWave))
        c->GetRange(&start, &end);
    ++end;
    saveUndoWave(!cut);
    const int n = std::clamp(end - start, 0, 128 - std::clamp(start, 0, 128));
    std::memmove(g_synthScratchWave.data.data(), w->data.data() + start, size_t(2 * n));
    g_synthScratchWave.length = end - start;
    if (cut) {
        w->copyRange(start, *w, end, 128);
        if (end < 128)
            std::memset(w->data.data() + end, 0, size_t(2 * (128 - end)));
        if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
            c->SetRange(-1, start);
    }
    drawWaveCtrl(0);
    med::debugTrace("DrawWF %d\n", 1);
    if (SynthWaveCtrl* c = waveCtrl(kScratch)) {
        med::debugTrace("Wave2\n");
        c->SetWave(&g_synthScratchWave);
    }
}

// 0x4A57E0 "Paste": the scratch wave into the sound's wave at the range's
// start, the rest moved up (what passes sample 127 is lost; the length
// stays).
void SynthEdDlg::pasteWaveRange()
{
    med::SynthWave* w = hasCurrentWave() ? g_synthEdSound->getCurrentWave() : nullptr;
    if (nIDDlgItem != kWave || !w)
        return;
    int start = 0;
    if (SynthWaveCtrl* c = waveCtrl(kWave))
        c->GetRange(&start, nullptr);
    int n = g_synthScratchWave.length;
    const int dst = start + n;
    saveUndoWave(0);
    if (dst < 128)
        w->copyRange(dst, *w, start, 128 - n);   // (MED: to = 128, clipped here to stay in the wave)
    else
        n += 128 - dst;
    if (n > 0)
        std::memmove(w->data.data() + start, g_synthScratchWave.data.data(), size_t(2 * n));
    drawWaveCtrl(0);
}

// 0x4A58A0 "Clear": the range set to 0.
void SynthEdDlg::clearWaveRange()
{
    if (!g_synthEdActiveWave)
        return;
    int start = 0, end = 0;
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->GetRange(&start, &end);
    saveUndoWave(nIDDlgItem == kScratch);
    if (start >= 0 && end >= start && end < 128)
        std::memset(g_synthEdActiveWave->data.data() + start, 0, size_t(2 * (end - start) + 2));
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A5930 "Double": the range an octave up (every other sample, twice).
void SynthEdDlg::doubleFrequency()
{
    if (!g_synthEdActiveWave)
        return;
    int start = 0, end = 0;
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->GetRange(&start, &end);
    const int half = (end - start) / 2;
    saveUndoWave(nIDDlgItem == kScratch);
    auto& d = g_synthEdActiveWave->data;
    for (int i = 0; i < half; i++)
        d[size_t(start + i)] = int16_t(d[size_t(start + 2 * i)] & 0xFF00);
    for (int j = 0; j < half; j++)
        d[size_t(start + j + half)] = int16_t(d[size_t(start + j)] & 0xFF00);
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A5A20 "Rev"
void SynthEdDlg::reverseWaveRange()
{
    if (!g_synthEdActiveWave)
        return;
    int start = 0, end = 0;
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->GetRange(&start, &end);
    saveUndoWave(nIDDlgItem == kScratch);
    auto& d = g_synthEdActiveWave->data;
    while (start < end) {
        const int16_t t = d[size_t(start)];
        d[size_t(start)] = int16_t(d[size_t(end)] & 0xFF00);
        d[size_t(end)] = int16_t(t & 0xFF00);
        ++start;
        --end;
    }
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A5AF0 ">>": the range moved up a sample, a 0 at its start.
void SynthEdDlg::insertWaveSample()
{
    if (!g_synthEdActiveWave)
        return;
    int start = 0, end = 0;
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->GetRange(&start, &end);
    ++end;
    saveUndoWave(nIDDlgItem == kScratch);
    if (start < 0 || start > 127)
        return;
    // (MED moved end - start samples, writing past sample 127 when the range ended there)
    const int n = std::min(end - start, 127 - start);
    auto& d = g_synthEdActiveWave->data;
    if (n > 0)
        std::memmove(d.data() + start + 1, d.data() + start, size_t(2 * n));
    d[size_t(start)] = 0;
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A5B90 "<<": the range moved down a sample. MED zeroed the sample after
// the range (the range's last one stays doubled).
void SynthEdDlg::deleteWaveSample()
{
    if (!g_synthEdActiveWave)
        return;
    int start = 0, end = 0;
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->GetRange(&start, &end);
    ++end;
    saveUndoWave(nIDDlgItem == kScratch);
    if (start < 0 || start > 127)
        return;
    auto& d = g_synthEdActiveWave->data;
    const int n = std::min(end - (start + 1), 127 - start);
    if (n > 0)
        std::memmove(d.data() + start, d.data() + start + 1, size_t(2 * n));
    if (end < 128)
        d[size_t(end)] = 0;
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// ---- the presets (Presets menu) -------------------------------------------------

// 0x4A5D10: sin(i * 2 * pi / length) * 32767, in x87 precision.
void SynthEdDlg::genSine()
{
    if (!g_synthEdActiveWave)
        return;
    const int len = g_synthEdActiveWave->length;
    saveUndoWave(nIDDlgItem == kScratch);
    for (int i = 0; i < len && i < 128; i++) {
        const long double v = std::sin(static_cast<long double>(i) * 2.0L * 3.14159265358979323846L /
                                       static_cast<long double>(len)) * 32767.0L;
        g_synthEdActiveWave->data[size_t(i)] = int16_t(static_cast<int32_t>(v) & 0xFF00);   // _ftol
    }
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A5DC0
void SynthEdDlg::genTriangle()
{
    if (!g_synthEdActiveWave)
        return;
    const int len = g_synthEdActiveWave->length;
    saveUndoWave(nIDDlgItem == kScratch);
    auto& d = g_synthEdActiveWave->data;
    const int q = len / 4, q3 = 3 * len / 4;
    for (int i = 0; i < q && i < 128; i++)
        d[size_t(i)] = int16_t((i * 130908 / len) & 0xFF00);
    for (int i = q; i < q3 && i < 128; i++)
        d[size_t(i)] = int16_t(((i - q) * -130908 / len + 0x7FFF) & 0xFF00);
    for (int i = q3; i < len && i < 128; i++)
        d[size_t(i)] = int16_t(((i - q3) * 131068 / len + 0x8000) & 0xFF00);
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A5EE0 (Pulse)
void SynthEdDlg::genSquare()
{
    if (!g_synthEdActiveWave)
        return;
    const int len = g_synthEdActiveWave->length;
    saveUndoWave(nIDDlgItem == kScratch);
    auto& d = g_synthEdActiveWave->data;
    const int half = len / 2;
    for (int i = 0; i < half && i < 128; i++)
        d[size_t(i)] = 32512;   // 0x7F00
    for (int i = half; i < len && i < 128; i++)
        d[size_t(i)] = int16_t(-32768);   // 0x8000
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A5F80 (Ramp Up)
void SynthEdDlg::genSawUp()
{
    if (!g_synthEdActiveWave)
        return;
    const int len = g_synthEdActiveWave->length;
    saveUndoWave(nIDDlgItem == kScratch);
    for (int i = 0; i < len && i < 128; i++)
        g_synthEdActiveWave->data[size_t(i)] = int16_t((i * 0xFFFF / len + 0x8000) & 0xFF00);
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A6000 (Ramp Down)
void SynthEdDlg::genSawDown()
{
    if (!g_synthEdActiveWave)
        return;
    const int len = g_synthEdActiveWave->length;
    saveUndoWave(nIDDlgItem == kScratch);
    for (int i = 0; i < len && i < 128; i++)
        g_synthEdActiveWave->data[size_t(i)] = int16_t((0x7FFF - i * 0xFFFF / len) & 0xFF00);
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A6080: rand() seeded from the performance counter.
void SynthEdDlg::genNoise()
{
    if (!g_synthEdActiveWave)
        return;
    const int len = g_synthEdActiveWave->length;
    Srand(uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()));
    saveUndoWave(nIDDlgItem == kScratch);
    for (int i = 0; i < len && i < 128; i++) {
        const long double v = static_cast<long double>(Rand()) * 65535.0f * 3.0518509e-05f - 32768.0f;
        g_synthEdActiveWave->data[size_t(i)] = int16_t(static_cast<int32_t>(v) & 0xFF00);
    }
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A6130 (Clear)
void SynthEdDlg::clearWave()
{
    if (!g_synthEdActiveWave)
        return;
    const int len = g_synthEdActiveWave->length;
    saveUndoWave(nIDDlgItem == kScratch);
    std::memset(g_synthEdActiveWave->data.data(), 0, size_t(2 * std::clamp(len, 0, 128)));
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// ---- the Tools menu ---------------------------------------------------------------

// 0x4A6190: Change Volume (DIALOG 144) over the editor, modal.
void SynthEdDlg::openVolumeDlg()
{
    auto dlg = std::make_unique<SynthEdVolDlg>();
    dlg->onClosed = [](int) { Ui().set_sub_dialog(0); };
    Ui().set_sub_dialog(144);
    ui::Dialog::Embed(std::move(dlg));
}

// 0x4A6210: Stretch (DIALOG 145).
void SynthEdDlg::openStretchDlg()
{
    auto dlg = std::make_unique<SynthEdStretchDlg>();
    dlg->onClosed = [](int) { Ui().set_sub_dialog(0); };
    Ui().set_sub_dialog(145);
    ui::Dialog::Embed(std::move(dlg));
}

// 0x4A62B0 (SynthEdVolDlg's OK): the range scaled by MED.cfg 2102 percent.
void SynthEdDlg::ApplyVolume()
{
    if (!g_synthEdActiveWave)
        return;
    const int level = med::Config::getValue(2102);
    int start = 0, end = 0;
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->GetRange(&start, &end);
    saveUndoWave(nIDDlgItem == kScratch);
    for (int i = std::max(start, 0); i <= end && i < 128; i++) {
        const int v = level * int(g_synthEdActiveWave->data[size_t(i)]) / 100;
        g_synthEdActiveWave->data[size_t(i)] = int16_t(v & 0xFF00);
    }
    drawWaveCtrl(nIDDlgItem == kScratch);
}

// 0x4A6390 (SynthEdStretchDlg's OK): the range's start moves by MED.cfg
// 2103 samples; both sides of it are resampled from the undo copy to fit.
void SynthEdDlg::ApplyStretch()
{
    if (!g_synthEdActiveWave)
        return;
    const int by = med::Config::getValue(2103);
    int start = 0;
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->GetRange(&start, nullptr);
    const int len = g_synthEdActiveWave->length;
    int split = start + by;
    if (split <= 0)
        split = 1;
    if (split > len - 1)
        split = len - 1;
    saveUndoWave(nIDDlgItem == kScratch);
    if (start >= 0 && start <= 128 && split > 0 && len <= 128) {
        med::synthWaveStretch(g_synthUndoWave.data.data(), g_synthEdActiveWave->data.data(), start, split);
        med::synthWaveStretch(g_synthUndoWave.data.data() + start, g_synthEdActiveWave->data.data() + split,
                              len - start, len - split);
    }
    drawWaveCtrl(nIDDlgItem == kScratch);
    if (SynthWaveCtrl* c = waveCtrl(nIDDlgItem))
        c->SetRange(split, split);
}

// 0x4A76C0 Tools > Do Morphing: the waves between the morphing start and
// the current one become steps from the one to the other.
void SynthEdDlg::morphWaves()
{
    if (g_synthMorphFromIndex < 0)
        throw med::OM_Error_Misc(med::loadStr(455));
    if (!g_synthEdSound)
        return;
    int lo = g_synthMorphFromIndex, hi = g_synthEdSound->currentWave;
    if (lo >= hi)
        std::swap(lo, hi);
    if (lo < hi && hi < int(g_synthEdSound->waves.size())) {
        const int steps = hi - lo;
        const med::SynthWave& a = g_synthEdSound->waves[size_t(lo)];
        const med::SynthWave& b = g_synthEdSound->waves[size_t(hi)];
        for (int k = lo + 1, step = 1; k < hi; k++, step++) {
            med::SynthWave& w = g_synthEdSound->waves[size_t(k)];
            for (size_t i = 0; i < 128; i++) {
                const int16_t delta = int16_t(step * (int(b.data[i]) - int(a.data[i])) / steps);
                w.data[i] = int16_t((uint16_t(a.data[i]) + delta) & 0xFF00);
            }
        }
        drawWaveCtrl(0);
    }
}

// ---- the waves (New / New Here / Del / Del Last) -----------------------------------
// The player reads the waves while the song plays: the vector changes under
// the song lock (MED changed it unlocked).

// 0x4A7970 "New Here": an empty 128-sample wave at the current one (64 at most).
void SynthEdDlg::insertWave()
{
    med::SynthSound* s = g_synthEdSound;
    if (!s || s->waves.size() >= 64)
        return;
    med::SynthWave w;
    w.length = 128;
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        const size_t at = std::min(size_t(std::max(s->currentWave, 0)), s->waves.size());
        s->waves.insert(s->waves.begin() + std::ptrdiff_t(at), w);
    }
    if (hDlg)
        hDlg->OnUserMessage(0x505, 0, 0);
}

// 0x4A7A90 "New": an empty 128-sample wave at the end.
void SynthEdDlg::appendWave()
{
    med::SynthSound* s = g_synthEdSound;
    if (!s || s->waves.size() >= 64)
        return;
    med::SynthWave w;
    w.length = 128;
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->waves.push_back(w);
    }
    if (hDlg)
        hDlg->OnUserMessage(0x505, 0, 0);
}

// 0x4A66C0 "Del": the current wave (not a hybrid's sample).
void SynthEdDlg::deleteCurrentWave()
{
    med::SynthSound* s = g_synthEdSound;
    if (!s)
        return;
    const uint32_t cur = uint32_t(s->currentWave);
    if (!(cur < s->waves.size() && (cur || !g_synthEdIsHybrid)))
        return;
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->waves.erase(s->waves.begin() + std::ptrdiff_t(cur));
        if (s->currentWave > 0)
            s->currentWave--;
    }
    if (hDlg)
        hDlg->OnUserMessage(0x505, 0, 0);
}

// 0x4A67B0 "Del Last"
void SynthEdDlg::deleteLastWave()
{
    med::SynthSound* s = g_synthEdSound;
    if (!s || s->waves.empty())
        return;
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->waves.pop_back();
        const int n = int(s->waves.size());
        if (n == 0)
            s->currentWave = 0;
        else if (uint32_t(s->currentWave) >= uint32_t(n))
            s->currentWave = n - 1;
    }
    if (hDlg)
        hDlg->OnUserMessage(0x505, 0, 0);
}

// ---- the File menu ------------------------------------------------------------------

// 0x4A7B30 File > New Sound: the current instrument becomes a synth sound
// of one empty wave, volume program "40 END", waveform program "00 END".
void SynthEdDlg::newSynthSound()
{
    med::Song* song = Song();
    if (!song)
        return;
    const int cur = song->curInstrument;
    const med::Sample* smp = (cur >= 0 && cur < med::MaxInstruments) ? song->samples[size_t(cur)].get() : nullptr;
    g_synthEdIsHybrid = smp && smp->length() != 0;
    auto sound = std::make_unique<med::SynthSound>();
    med::SynthWave w;
    w.length = 128;
    sound->waves.resize(1, w);
    sound->volTable[1] = 0xFF;
    sound->wfTable[1] = 0xFF;
    sound->volTable[0] = 0x40;
    sound->wfTable[0] = 0;
    sound->volTableLen = 2;
    sound->wfTableLen = 2;
    med::Instrument* inst = song->instrument(unsigned(cur));
    if (!inst)
        return;
    med::SynthSound* raw = sound.get();
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        inst->setSynthSound(std::move(sound));
    }
    g_synthEdSound = raw;
    if (!inst->volume)
        inst->setVolume(0x7F);
    refreshAll();   // MDialog::subclassEditControls
    drawWaveCtrl(0);
    OnUserMessage(0x500, 0, cur);
}

// 0x4A3570 File > Open Sound: any instrument file into the current instrument.
void SynthEdDlg::loadSynthSound()
{
    if (!Song())
        return;
    const std::vector<files::Filter> filters = {{MenuTitle(med::loadStr(674).c_str()), "oms"},
                                                {med::loadStr(666), "*"}};
    files::Open(filters, [](const std::string& path) {
        med::Song* song = Song();
        if (path.empty() || !song)
            return;
        Guarded([&] { song->loadInstrumentFile(unsigned(song->curInstrument), path, false); });
        if (SynthEdDlg* d = Current())
            d->OnUserMessage(0x500, 0, song->curInstrument);
    });
}

// 0x4A35D0 File > Save Sound: the current instrument as an .oms file
// (MED's demo gate, app_hasAltRegName, is dropped).
void SynthEdDlg::saveSynthSound()
{
    med::Song* song = Song();
    if (!song)
        return;
    const med::Instrument* inst = song->instrument(unsigned(song->curInstrument));
    const std::string name = Sanitized(inst ? inst->name : std::string());
    // GetSaveFileName appended the first three letters of MED's "omsyn"
    files::Save({{med::loadStr(674), "oms"}}, (name.empty() ? std::string("Untitled") : name) + ".oms",
                [](const std::string& path) {
                    med::Song* s = Song();
                    if (!s)
                        return;
                    Guarded([&] {
                        if (path.empty())
                            throw med::OM_Error_Misc(med::loadStr(231));
                        s->saveSynthInstrFile(unsigned(s->curInstrument), path);
                    });
                });
}

// ---- start-up -----------------------------------------------------------------------

// 0x4A7590 registerSynthEdClasses: SynthWaveClass and SynthProgClass.
MED_UI_STARTUP(20)
{
    ui::RegisterCustomClass("SynthWaveClass", [] { return std::make_unique<SynthWaveCtrl>(); });
    ui::RegisterCustomClass("SynthProgClass", [] { return std::make_unique<SynthProgCtrl>(); });
}

MED_UI_STARTUP(60)
{
    const SynthEdUi& ui = Ui();
    // MENU 143's titles for the editor's menu row
    std::vector<slint::SharedString> titles;
    for (const generated::MenuNode& n : generated::Menu(generated::MenuId::SynthEditor))
        titles.emplace_back(MenuTitle(n.text));
    ui.set_menu_titles(std::make_shared<slint::VectorModel<slint::SharedString>>(titles));
    ui.on_menu([](int index, float x, float y) {
        if (SynthEdDlg* d = SynthEdDlg::Current())
            d->ShowMenu(index, x, y);
    });
    ui.on_close([] {
        if (SynthEdDlg* d = SynthEdDlg::Current())
            d->SendCommand(ui::IDCANCEL, ui::BN_CLICKED);
    });
    ui.on_accept([] {
        if (SynthEdDlg* d = SynthEdDlg::Current())
            d->SendCommand(ui::IDOK, ui::BN_CLICKED);
    });
    ui.on_sub_command([](int id) {
        if (ui::Dialog* d = ui::OpenDialog(Ui().get_sub_dialog()))
            d->SendCommand(id, ui::BN_CLICKED);
    });

    // cmd_openSynthEditor (0x448500): Window > Synth Editor and its toolbar button
    for (int id : {40047, 40101})
        commands::Register(id, {[] { SynthEdDlg::Open(); }, nullptr, [] { return SynthEdDlg::Current() != nullptr; }});
    // MENU 143's ids, for whoever runs them by id
    for (int id = 40186; id <= 40201; id++)
        commands::Register(id, {[id] {
                                    if (SynthEdDlg* d = SynthEdDlg::Current(); d && SynthEdDlg::MenuEnabled(id))
                                        d->MenuCommand(id);
                                },
                                [id] { return SynthEdDlg::Current() && SynthEdDlg::MenuEnabled(id); }});

    // Song+10380: the song's 0x500 (Song::setCurrentInstrument) to the editor
    ui::OnInstrMsg(med::InstrWindow::SynthEditor, [](med::InstrMsg msg, uintptr_t, intptr_t lParam) {
        if (msg == med::InstrMsg::SelectInstrument)
            if (SynthEdDlg* d = SynthEdDlg::Current())
                d->OnUserMessage(0x500, 0, lParam);
    });
    // The sound being edited belongs to the song: when the song or the
    // instrument is replaced the editor shows the new one (MED kept a
    // dangling pointer).
    ui::OnMainMsg(med::MainMsg::SongChanged, [](uintptr_t, intptr_t) {
        SynthEdDlg* d = SynthEdDlg::Current();
        med::Song* song = Song();
        if (d)
            d->OnUserMessage(0x500, 0, song ? song->curInstrument : 0);
    });
    auto revalidate = [](uintptr_t, intptr_t) {
        SynthEdDlg* d = SynthEdDlg::Current();
        if (!d)
            return;
        med::SynthSound* now = nullptr;
        if (med::Song* song = Song())
            if (med::Instrument* inst = song->instrument(unsigned(g_shownInstr)))
                if (inst->type == med::InstrumentType::Synth)
                    now = inst->synth.get();
        if (now != g_synthEdSound)
            d->OnUserMessage(0x500, 0, g_shownInstr);
    };
    ui::OnMainMsg(med::MainMsg::InstrumentChanged, revalidate);
    ui::OnMainMsg(med::MainMsg::InstrumentsChanged, revalidate);
    // DialogManager::refreshControl for the dialog's own ids (MED.cfg 2100 / 2101 ...)
    ui::OnRefreshControl([](int id, bool) {
        if (SynthEdDlg* d = SynthEdDlg::Current())
            if ((id >= 1240 && id <= 1281))
                d->RefreshControl(id);
    });
}

} // namespace synthed
