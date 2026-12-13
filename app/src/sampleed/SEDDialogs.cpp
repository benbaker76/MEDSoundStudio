#include "sampleed/SEDDialogs.h"

#include "LangStrings.h"
#include "sampleed/SampleEdWin.h"
#include "sampleed/SampleRecorder.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/Player.h>
#include <med/Sample.h>
#include <med/Song.h>

#include <climits>
#include <cstdlib>
#include <mutex>

namespace sampleed {

namespace {

using K = SEDDlg::Kind;

SEDDlg::Bind bind(int id, K kind, int option = 0)
{
    SEDDlg::Bind b;
    b.id = id;
    b.kind = kind;
    b.option = option;
    return b;
}

SEDDlg::Bind button(int id, std::function<void()> fn)
{
    SEDDlg::Bind b = bind(id, K::Button);
    b.run = std::move(fn);
    return b;
}

SEDDlg::Bind textOf(int id, std::function<long()> fn)
{
    SEDDlg::Bind b = bind(id, K::Text);
    b.value = std::move(fn);
    return b;
}

SEDDlg::Bind combo(int id, int option, std::vector<int> strings)
{
    SEDDlg::Bind b = bind(id, K::Combo, option);
    b.fill = [strings](ui::Dialog& d, int ctl) {
        for (int s : strings)
            d.AddString(ctl, strings::Get(s));
    };
    return b;
}

// NoteAndFreqClass: 0x502 set (lParam Hz), 0x503 get (lParam int*)
// (0x493F60 / 0x493F80); NoteButtonClass: 0x500 set (lParam note),
// 0x501 get (lParam uint8*) (0x493F20 / 0x493F40).
SEDDlg::Bind noteAndFreq(int id, int option)
{
    SEDDlg::Bind b = bind(id, K::Note, option);
    b.setMsg = 0x502;
    b.getMsg = 0x503;
    return b;
}

SEDDlg::Bind noteButton(int id, int option)
{
    SEDDlg::Bind b = bind(id, K::Note, option);
    b.setMsg = 0x500;
    b.getMsg = 0x501;
    return b;
}

SampleEdWin* win()
{
    SampleEdWin* w = SampleEdWin::GetInstance();
    if (w)
        w->Sync();
    return w;
}
med::Song* song() { return med::app().curSong.get(); }

// The open SED dialogs, refreshed when an option they show changes elsewhere.
std::vector<SEDDlg*>& openDialogs()
{
    static std::vector<SEDDlg*> v;
    return v;
}

} // namespace

SEDDlg::SEDDlg(int resourceId, std::vector<Bind> binds, void (*onOk)())
    : ui::Dialog(resourceId), binds_(std::move(binds)), onOk_(onOk)
{
}

SEDDlg::~SEDDlg() = default;

const SEDDlg::Bind* SEDDlg::find(int id) const
{
    for (const Bind& b : binds_)
        if (b.id == id)
            return &b;
    return nullptr;
}

int SEDDlg::optionOf(size_t i) const
{
    const Bind& b = binds_[i];
    if ((b.kind == Spin || b.kind == ScrollText) && i > 0)
        return binds_[i - 1].option;
    if (b.kind == RadioMember) {
        for (size_t j = i; j-- > 0;)
            if (binds_[j].kind == Radio)
                return binds_[j].option;
    }
    return b.option;
}

void SEDDlg::rangeOf(size_t i, int* lo, int* hi) const
{
    const Bind& b = binds_[i];
    *lo = b.minimum;
    *hi = b.maximum;
    if (b.minimum == b.maximum) {
        if (const med::ConfigEntry* e = med::Config::findById(optionOf(i))) {
            *lo = e->min;
            *hi = e->max;
        }
    }
}

// DialogManager's setter (0x44F6C0): Config::set with its onChange; then
// the dialog's controls show the options again.
void SEDDlg::setOption(int option, int value)
{
    med::Config::set(option, value, false);
    for (SEDDlg* d : openDialogs())
        d->Refresh();
}

// DialogManager::refreshControl (0x451E00): a control re-reads its option.
void SEDDlg::refreshAt(size_t i)
{
    const Bind& b = binds_[i];
    const int v = med::Config::getValue(optionOf(i));
    switch (b.kind) {
    case Check:
        ui::Dialog::Check(b.id, v != 0);
        break;
    case Edit:
        if (!typed_.count(b.id))
            SetInt(b.id, v);
        break;
    case Custom:
        SetText(b.id, b.text ? b.text() : std::string());
        break;
    case Text:
        if (b.value)
            SetText(b.id, std::to_string(static_cast<unsigned long>(b.value())));
        break;
    case Scroll:
    case Spin: {
        int lo = 0, hi = 0;
        rangeOf(i, &lo, &hi);
        if (lo != hi)
            SetRange(b.id, lo, hi);
        else
            SetRange(b.id, INT_MIN / 2, INT_MAX / 2);
        SetPos(b.id, v);
        break;
    }
    case ScrollText:
        SetInt(b.id, v);
        break;
    case Radio:
    case RadioMember: {
        // the group's index of this button
        size_t first = i;
        while (first > 0 && binds_[first].kind != Radio)
            --first;
        ui::Dialog::Check(b.id, int(i - first) == v);
        break;
    }
    case Combo:
        SetCurSel(b.id, v);
        break;
    case Note:
        if (ui::CustomControl* c = CustomAt(b.id))
            c->Message(b.setMsg, 0, v);
        break;
    case Button:
        break;
    }
}

void SEDDlg::Refresh(int id)
{
    if (refreshSub_ < 0)
        return;
    for (size_t i = 0; i < binds_.size(); i++)
        if (!id || binds_[i].id == id)
            refreshAt(i);
}

// WM_INITDIALOG: the combo boxes filled (CtrlDesc +36), every control set.
void SEDDlg::OnInit()
{
    for (const Bind& b : binds_)
        if (b.kind == Combo && b.fill)
            b.fill(*this, b.id);
    openDialogs().push_back(this);
    refreshSub_ = 1;
    Refresh();
    SEDDlg* self = this;
    onClosed = [self, prev = onClosed](int r) {
        auto& v = openDialogs();
        for (size_t i = 0; i < v.size(); i++)
            if (v[i] == self) {
                v.erase(v.begin() + long(i));
                break;
            }
        if (prev)
            prev(r);
    };
}

// 0x810A: the edit's text, parsed (GetDlgItemInt, signed), as its option.
void SEDDlg::commitEdit(int id)
{
    typed_.erase(id);
    for (size_t i = 0; i < binds_.size(); i++) {
        if (binds_[i].id != id || binds_[i].kind != Edit)
            continue;
        bool ok = false;
        const int v = Int(id, &ok);
        if (ok)
            setOption(binds_[i].option, v);
        else
            refreshAt(i);
    }
}

// MDialog::onCommand (0x4526F0): OK closes, then onOK (vtable +4); Cancel
// closes; the rest is DialogManager::handleControlCommand.
void SEDDlg::OnCommand(int id, int code)
{
    if (id == ui::IDOK && code == ui::BN_CLICKED) {
        // the focus leaving an edit committed it before the button's WM_COMMAND
        const std::set<int> typed = typed_;
        for (int e : typed)
            commitEdit(e);
        void (*apply)() = onOk_;
        End(ui::IDOK);
        if (apply)
            apply();
        return;
    }
    if (id == ui::IDCANCEL && code == ui::BN_CLICKED) {
        End(ui::IDCANCEL);
        return;
    }
    for (size_t i = 0; i < binds_.size(); i++) {
        const Bind& b = binds_[i];
        if (b.id != id)
            continue;
        switch (b.kind) {
        case Check:
            if (code == ui::BN_CLICKED)
                setOption(b.option, med::Config::getValue(b.option) ? 0 : 1);
            return;
        case Edit:
            if (code == ui::EN_KILLFOCUS)
                commitEdit(id);
            return;
        case Button:
            if (code == ui::BN_CLICKED && b.run) {
                b.run();
                Refresh();
            }
            return;
        case Radio:
        case RadioMember:
            if (code == ui::BN_CLICKED) {
                size_t first = i;
                while (first > 0 && binds_[first].kind != Radio)
                    --first;
                setOption(binds_[first].option, int(i - first));
            }
            return;
        case Combo:
            if (code == ui::CBN_SELCHANGE)
                setOption(b.option, CurSel(id));
            return;
        case Note:
            if (ui::CustomControl* c = CustomAt(id)) {
                if (b.getMsg == 0x501) {
                    uint8_t note = 0xFF;
                    const intptr_t r = c->Message(b.getMsg, 0, reinterpret_cast<intptr_t>(&note));
                    setOption(b.option, note != 0xFF ? note : int(r));
                } else {
                    int freq = INT_MIN;
                    const intptr_t r = c->Message(b.getMsg, 0, reinterpret_cast<intptr_t>(&freq));
                    setOption(b.option, freq != INT_MIN ? freq : int(r));
                }
            }
            return;
        default:
            return;
        }
    }
}

// WM_HSCROLL / UDN_DELTAPOS: a scroll bar's or an up-down's new position.
void SEDDlg::OnScroll(int id, int pos)
{
    for (size_t i = 0; i < binds_.size(); i++) {
        const Bind& b = binds_[i];
        if (b.id == id && (b.kind == Scroll || b.kind == Spin)) {
            if (b.kind == Spin)
                typed_.erase(binds_[i - 1].id);
            setOption(optionOf(i), pos);
            return;
        }
    }
}

void SEDDlg::OnText(int id, const std::string& text)
{
    (void)text;
    if (const Bind* b = find(id); b && b->kind == Edit)
        typed_.insert(id);
}

// ---- the onOK functions --------------------------------------------------------

// 0x49B430
void SampleEdApplyAdjustDC()
{
    if (SampleEdWin* w = win())
        w->AdjustDC(med::Config::getValue(1900) << 8);
}

// 0x49B460: the length grows by Config 1921 at the end (1924 set) or the start.
void SampleEdApplyNewLength()
{
    if (SampleEdWin* w = win()) {
        const int len = w->Current() ? w->Current()->length() : 0;
        const unsigned mode = 2 - (med::Config::getValue(1924) != 0);
        w->SetLength(len + med::Config::getValue(1921), mode);
    }
}

// 0x49B570
void SampleEdApplyVolume()
{
    if (SampleEdWin* w = win())
        w->VolumeRamp(med::Config::getValue(1901), med::Config::getValue(1902), med::Config::getValue(1903) != 0);
}

// 0x49B6D0
void SampleEdApplyChangeRate()
{
    if (SampleEdWin* w = win())
        w->ChangeRate(med::Config::getValue(1905), med::Config::getValue(1906));
}

// 0x49B710
void SampleEdApplyMix()
{
    if (SampleEdWin* w = win())
        w->MixClipboard(med::Config::getValue(1912), med::Config::getValue(1913));
}

// 0x49B740
void SampleEdApplyFilter()
{
    if (SampleEdWin* w = win())
        w->FirFilter(med::Config::getValue(1914), med::Config::getValue(1915), med::Config::getValue(1916),
                     med::Config::getValue(1917));
}

// 0x49B790
void SampleEdApplyEcho()
{
    if (SampleEdWin* w = win())
        w->Echo(med::Config::getValue(1918), med::Config::getValue(1919));
}

// 0x49B7C0
void SampleEdApplyNoise()
{
    if (SampleEdWin* w = win())
        w->AddNoise(med::Config::getValue(1907));
}

// 0x49B7F0
void SampleEdApplyCompressExpand()
{
    if (SampleEdWin* w = win())
        w->CompressExpand(med::Config::getValue(1947));
}

// 0x49B820
void SampleEdApplyChord()
{
    if (SampleEdWin* w = win())
        w->CreateChord(uint8_t(med::Config::getValue(1925)), uint8_t(med::Config::getValue(1926)),
                       uint8_t(med::Config::getValue(1927)), uint8_t(med::Config::getValue(1928)),
                       med::Config::isEnabled(1933), med::Config::isEnabled(1934));
}

// 0x49B890: Config 1945 is 100..200 %; the stretch is what exceeds 100.
// (MED also passed the instrument's rate, which timeStretch never read.)
void SampleEdApplyTimeStretch()
{
    if (SampleEdWin* w = win()) {
        const unsigned grain = unsigned(med::Config::getValue(1946));
        const float percent = float(double(med::Config::getValue(1945)) - 100.0);
        w->TimeStretch(percent, grain);
    }
}

// 0x49B900: the current slot gets a sample of the recording's size (1941
// frames, 1942 stereo, 1943 16-bit) at volume 127, then recordSample with
// the device (1938) and the rate.
void SampleEdApplyRecord()
{
    med::Song* s = song();
    SampleEdWin* w = win();
    if (!s || !w)
        return;
    const int idx = s->curInstrument;
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        med::Sample* smp = s->sample(idx);
        std::unique_ptr<med::Sample> fresh;
        if (!smp) {
            fresh = std::make_unique<med::Sample>();
            smp = fresh.get();
        }
        smp->is16Bit = med::Config::isEnabled(1943);
        smp->setChannels(med::Config::isEnabled(1942) + 1);
        smp->resize(med::Config::getValue(1941), true);
        if (fresh)
            s->setInstrumentSample(idx, std::move(fresh));
        else
            s->setCurrentInstrument(idx);   // setInstrumentSample with the same sample: the refresh
        if (unsigned(idx) < 0x3F)
            if (med::Instrument* ins = s->instrument(unsigned(idx)))
                ins->setVolume(127);
    }
    // the window learns of the new sample now (MED: Song's SendMessage 0x500)
    w->WndProc(SEW_SELECT_INSTRUMENT, 0, idx);
    w->RecordSample(med::Config::getValue(1938), GetRecordRate());
}

// 0x4932E0: the chord's notes (1925..1928) from Basic 1929, Third 1930,
// Fourth 1931 and Inversion 1932; an inversion the chord has no note for
// goes back to 0 first.
void UpdateChordNotes()
{
    const int basic = med::Config::getValue(1929);
    const int inversion = med::Config::getValue(1932);
    const int third = med::Config::getValue(1930);
    const int fourth = med::Config::getValue(1931);
    if (!fourth && ((!third && inversion > 1) || inversion > 2)) {
        med::Config::set(1932, 0, false);
        return;
    }
    const uint8_t step = basic == 2 ? 5 : uint8_t((basic != 1) + 3);
    const uint8_t root2 = uint8_t(step + 37);
    uint8_t n2 = root2, n3 = 0, n4;
    if (basic == 0) {
        n3 = uint8_t(root2 + third + 1);
        n4 = uint8_t(root2 + fourth + 4);
    } else if (basic == 1) {
        n3 = uint8_t(root2 + third + 2);
        n4 = uint8_t(root2 + fourth + 5);
    } else if (basic == 2) {
        n3 = uint8_t(root2 + third);
        n4 = uint8_t(root2 + fourth + 3);
    } else {
        n4 = root2;
    }
    if (inversion) {
        if (inversion == 1) {
            n2 = uint8_t(root2 - 12);
            n3 = uint8_t(n3 - 12);
        } else if (inversion == 2) {
            n3 = uint8_t(n3 - 12);
        }
        n4 = uint8_t(n4 - 12);
    }
    if (!third)
        n3 = 0;
    if (!fourth)
        n4 = 0;
    med::Config::set(1925, 37, false);
    med::Config::set(1926, n2, false);
    med::Config::set(1927, n3, false);
    med::Config::set(1928, n4, false);
}

// 0x492E30: 1921 the frames, 1922 whole sample lengths, 1923 the rest in
// hundredths (rounded); Config::setValue, no onChange.
void SetWorkspaceSize(int samples)
{
    SampleEdWin* w = win();
    if (!w || !w->Current())
        return;
    const int len = w->Current()->length();
    if (!len)
        return;
    const int v = samples < 0 ? 0 : samples;
    med::Config::setValue(1921, v, false);
    med::Config::setValue(1922, v / len, false);
    med::Config::setValue(1923, (len / 2 + 100 * (v % len)) / len, false);
}

// 0x493A10
int GetRecordRate()
{
    switch (med::Config::getValue(1939)) {
    case 0: return 11025;
    case 1: return 22050;
    case 2: return 44100;
    default: return med::Config::getValue(1940);
    }
}

// ---- the dialogs ---------------------------------------------------------------------

// 128: the table 0xD560E8 (vtable +44: 0x492E20; symbols.json's controlTable
// names are shifted by a class); "Calculate Average Deviation" (0x492E00).
std::unique_ptr<SEDDlg> MakeAdjustDCDlg()
{
    return std::make_unique<SEDDlg>(128,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1138, K::Edit, 1900),
                                        bind(1139, K::Spin),
                                        button(1140,
                                               [] {
                                                   if (SampleEdWin* w = win())
                                                       med::Config::set(1900, w->GetRangeDcOffset(), false);
                                               }),
                                    },
                                    SampleEdApplyAdjustDC);
}

// 129: the table 0xD57768 (0x49B5C0); the presets 0x49B4B0..0x49B550 ramp at once.
std::unique_ptr<SEDDlg> MakeVolumeDlg()
{
    auto ramp = [](int a, int b, bool n) {
        return [a, b, n] {
            if (SampleEdWin* w = win())
                w->VolumeRamp(a, b, n);
        };
    };
    return std::make_unique<SEDDlg>(
        129,
        std::vector<SEDDlg::Bind>{
            bind(1141, K::Scroll, 1901),
            textOf(1143, [] { return long(med::Config::getValue(1901)); }),   // 0x4930C0
            bind(1142, K::Scroll, 1902),
            textOf(1144, [] { return long(med::Config::getValue(1902)); }),   // 0x4930D0
            bind(1145, K::Check, 1903),
            bind(1146, K::Edit, 1904),
            bind(1147, K::Spin),
            button(1148, ramp(0, 100, false)),     // Fade In
            button(1149, ramp(100, 0, false)),     // Fade Out
            button(1151, ramp(50, 50, false)),     // Halve
            button(1153,                           // Double (clipping check as set)
                   [] {
                       if (SampleEdWin* w = win())
                           w->VolumeRamp(200, 200, med::Config::getValue(1903) != 0);
                   }),
            button(1155, ramp(10000, 10000, true)),   // Max
        },
        SampleEdApplyVolume);
}

// 130: the table 0xD56428 (0x493190).
std::unique_ptr<SEDDlg> MakeFilterDlg()
{
    return std::make_unique<SEDDlg>(130,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1150, K::Radio, 1914),
                                        bind(1152, K::RadioMember),
                                        bind(1154, K::RadioMember),
                                        bind(1156, K::RadioMember),
                                        bind(1157, K::Edit, 1915),
                                        bind(1158, K::Edit, 1916),
                                        bind(1159, K::Edit, 1917),
                                        bind(1182, K::Spin),
                                    },
                                    SampleEdApplyFilter);
}

// 131: the table 0xD57970 (0x49B700); the presets 0x49B5D0..0x49B650 resample at once.
std::unique_ptr<SEDDlg> MakePitchChgDlg()
{
    auto rate = [](int n, int o) {
        return [n, o] {
            if (SampleEdWin* w = win())
                w->ChangeRate(n, o);
        };
    };
    return std::make_unique<SEDDlg>(
        131,
        std::vector<SEDDlg::Bind>{
            noteAndFreq(1160, 1905),
            noteAndFreq(1161, 1906),
            button(1162, rate(1, 2)),             // Octave Up
            button(1163, rate(2, 1)),             // Octave Down
            button(1164, rate(10000, 10595)),     // Halfstep Up
            button(1165, rate(10595, 10000)),     // Halfstep Down
            button(1166,                          // Cancel Finetune (0x49B650)
                   [] {
                       SampleEdWin* w = win();
                       med::Song* s = song();
                       med::Player* p = med::app().player.get();
                       if (!w || !s || !p)
                           return;
                       med::Instrument* ins = s->instrument(unsigned(s->curInstrument));
                       const int ft = ins ? ins->fineTune : 0;
                       if (!ft)
                           return;
                       // Player+9478 + 144 * fineTune: note 37 of the finetune's row
                       w->ChangeRate(p->noteFreq[8][37], p->noteFreq[size_t(ft + 8)][37]);
                       std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
                       if (ins)
                           ins->setFineTune(0);
                   }),
            bind(1443, K::Check, 1948),
        },
        SampleEdApplyChangeRate);
}

// 132: the table 0xD566C0 (0x493210)
std::unique_ptr<SEDDlg> MakeCreateNoiseDlg()
{
    return std::make_unique<SEDDlg>(132,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1167, K::Edit, 1907),
                                        bind(1168, K::Spin),
                                    },
                                    SampleEdApplyNoise);
}

// 133: the table 0xD568F8 (0x493910); onOK was a no-op (0x4437E0).
std::unique_ptr<SEDDlg> MakeSettingsDlg()
{
    return std::make_unique<SEDDlg>(133,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1169, K::Radio, 1908),
                                        bind(1170, K::RadioMember),
                                        bind(1177, K::RadioMember),
                                        bind(1171, K::Scroll, 1909),
                                        bind(1175, K::ScrollText),
                                        bind(1172, K::Edit, 1910),
                                        bind(1173, K::Spin),
                                        bind(1174, K::Check, 1911),
                                        bind(1179, K::Edit, 1944),
                                    },
                                    nullptr);
}

// 134: the table 0xD56340 (0x493150). (Its vtable +16 is SEDDlg::alwaysTrue
// 0x493140 where the others have a false stub; MDialog's own code never
// read it on OK.)
std::unique_ptr<SEDDlg> MakeMixDlg()
{
    return std::make_unique<SEDDlg>(134,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1176, K::Scroll, 1912),
                                        bind(1180, K::ScrollText),
                                        bind(1178, K::Scroll, 1913),
                                        bind(1181, K::ScrollText),
                                    },
                                    SampleEdApplyMix);
}

// 136: the table 0xD565B0 (0x4931D0)
std::unique_ptr<SEDDlg> MakeEchoDlg()
{
    return std::make_unique<SEDDlg>(136,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1186, K::Edit, 1918),
                                        bind(1187, K::Spin),
                                        bind(1190, K::Edit, 1919),
                                        bind(1192, K::Spin),
                                        bind(1217, K::Check, 1920),
                                    },
                                    SampleEdApplyEcho);
}

// 137: the table 0xD573E0 (0x4956E0): the presets 0x493430..0x4935F0 set
// Basic / Third / Fourth / Inversion; Test Chord 0x4937E0 plays the notes,
// Mute 0x493840 stops; the combo boxes' items 0x493630..0x493770.
std::unique_ptr<SEDDlg> MakeCreateChordDlg()
{
    auto preset = [](int basic, int third, int fourth) {
        return [basic, third, fourth] {
            med::Config::set(1929, basic, false);
            med::Config::set(1930, third, false);
            med::Config::set(1931, fourth, false);
            med::Config::set(1932, 0, false);
        };
    };
    return std::make_unique<SEDDlg>(
        137,
        std::vector<SEDDlg::Bind>{
            noteButton(1188, 1925),
            noteButton(1189, 1926),
            noteButton(1191, 1927),
            noteButton(1193, 1928),
            button(1194, preset(0, 2, 0)),   // Major
            button(1195, preset(1, 2, 0)),   // Minor
            button(1196, preset(2, 2, 0)),   // Sus 4th
            button(1198, preset(1, 2, 1)),   // Minor 6
            button(1200, preset(0, 2, 3)),   // Major 7
            button(1201, preset(1, 2, 3)),   // Minor 7
            button(1197, preset(0, 2, 1)),   // Major 6
            button(1199, preset(0, 2, 2)),   // Dominant 7
            combo(1204, 1929, {419, 421, 422}),
            combo(1205, 1930, {423, 424, 425, 426}),
            combo(1203, 1931, {423, 427, 428, 420}),
            combo(1202, 1932, {429, 430, 431, 432}),
            bind(1206, K::Check, 1933),
            bind(1207, K::Check, 1934),
            button(1208,
                   [] {
                       med::Song* s = song();
                       med::Player* p = med::app().player.get();
                       if (!s || !p)
                           return;
                       for (int i = 0; i < 4; i++) {
                           const uint8_t note = uint8_t(med::Config::getValue(1925 + i));
                           if (note)
                               p->queueNote(s, note, i, s->curInstrument);
                       }
                   }),
            button(1209, [] { SampleEdWin::StopPlay(); }),   // SEDDlg::stopPlayer 0x493840
        },
        SampleEdApplyChord);
}

// 138 (0x492EA0, the table 0xD561A8 via 0x493040): MDialog(138, modal); the size starts at half the sample.
std::unique_ptr<SEDDlg> MakeWorkspaceDlg()
{
    SampleEdWin* w = win();
    const int len = (w && w->Current()) ? w->Current()->length() : 0;
    SetWorkspaceSize(len / 2);
    return std::make_unique<SEDDlg>(138,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1210, K::Scroll, 1922),
                                        bind(1212, K::ScrollText),
                                        bind(1211, K::Scroll, 1923),
                                        bind(1213, K::ScrollText),
                                        bind(1214, K::Edit, 1921),
                                        bind(1215, K::Radio, 1924),
                                        bind(1216, K::RadioMember),
                                    },
                                    SampleEdApplyNewLength);
}

// 139 (SEDNewDlg, modal; the table 0xD56AA0, 0x4939A0): 0x493960 warns that the slot's instrument goes.
std::unique_ptr<SEDDlg> MakeNewDlg()
{
    SEDDlg::Bind warn = bind(1222, K::Custom);
    warn.text = [] {
        med::Song* s = song();
        if (!s)
            return std::string();
        const int idx = s->curInstrument;
        med::Instrument* ins = s->instrument(unsigned(idx));
        if ((ins && ins->type != med::InstrumentType::Sample) || s->sample(idx))
            return strings::Get(433);
        return std::string();
    };
    return std::make_unique<SEDDlg>(139,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1219, K::Edit, 1935),
                                        bind(1220, K::Check, 1936),
                                        bind(1221, K::Check, 1937),
                                        warn,
                                    },
                                    SampleEdCreateNewSample);
}

// 140: the table 0xD56B88 (0x493BB0): the devices (0x493B40), the rate, the
// width and channels, the duration and its seconds (0x493A50).
std::unique_ptr<SEDDlg> MakeRecordDlg()
{
    SEDDlg::Bind devices = bind(1223, K::Combo, 1938);
    devices.fill = [](ui::Dialog& d, int id) {
        for (const std::string& n : SampleRecorder::DeviceNames())
            d.AddString(id, n);
    };
    return std::make_unique<SEDDlg>(
        140,
        std::vector<SEDDlg::Bind>{
            devices,
            bind(1224, K::Radio, 1939),
            bind(1225, K::RadioMember),
            bind(1226, K::RadioMember),
            bind(1227, K::RadioMember),
            bind(1228, K::Edit, 1940),
            bind(1229, K::Radio, 1943),
            bind(1230, K::RadioMember),
            bind(1231, K::Radio, 1942),
            bind(1232, K::RadioMember),
            bind(1233, K::Edit, 1941),
            textOf(1234,
                   [] {
                       const int rate = GetRecordRate();
                       return rate ? long(med::Config::getValue(1941) / rate) : 0L;
                   }),
        },
        SampleEdApplyRecord);
}

// 168: the table 0xD56810 (0x4938B0); "Estimate Period" (0x493880) takes
// findBestPeriod as the block size when it is 2..2048.
std::unique_ptr<SEDDlg> MakeTimeStretchDlg()
{
    return std::make_unique<SEDDlg>(168,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1406, K::Edit, 1945),
                                        bind(1407, K::Spin),
                                        bind(1408, K::Edit, 1946),
                                        button(1526,
                                               [] {
                                                   SampleEdWin* w = win();
                                                   if (!w)
                                                       return;
                                                   const int p = w->FindBestPeriod();
                                                   if (p && unsigned(p - 2) <= 0x7FE)
                                                       med::Config::set(1946, p, false);
                                               }),
                                    },
                                    SampleEdApplyTimeStretch);
}

// 169: the table 0xD56758 (0x4932A0): the level's edit and its scroll bar
// (-1000..1000, 0x493250 / 0x493260 read and write 1947).
std::unique_ptr<SEDDlg> MakeComprExpDlg()
{
    SEDDlg::Bind bar = bind(1409, K::Scroll, 1947);
    bar.minimum = -1000;
    bar.maximum = 1000;
    return std::make_unique<SEDDlg>(169,
                                    std::vector<SEDDlg::Bind>{
                                        bind(1410, K::Edit, 1947),
                                        bar,
                                    },
                                    SampleEdApplyCompressExpand);
}

// ---- the options' onChange callbacks (ConfigSchema: "program") ---------------------

namespace {

int curLength()
{
    SampleEdWin* w = win();
    return (w && w->Current()) ? w->Current()->length() : 0;
}

// 0x492F50: Factor changed: factor * length + adjust% of the length.
void onWorkspaceFactor(med::ConfigEntry* e)
{
    const int len = curLength();
    if (!len)
        return;
    SetWorkspaceSize(med::Config::getValue(1923) * len / 100 + e->value * len);
}

// 0x492FB0: Adjust changed.
void onWorkspaceAdjust(med::ConfigEntry* e)
{
    const int len = curLength();
    if (!len)
        return;
    SetWorkspaceSize(med::Config::getValue(1922) * len + e->value * len / 100);
}

// 0x493010: Samples changed.
void onWorkspaceSamples(med::ConfigEntry* e)
{
    if (curLength())
        SetWorkspaceSize(e->value);
}

void onChord(med::ConfigEntry*) { UpdateChordNotes(); }

// 0x4938F0: the display options redraw the view.
void onDisplay(med::ConfigEntry*)
{
    if (SampleEdWin* w = win())
        w->View().DrawWaveform();
}

// 0x493080 / 0x4930A0 / 0x493280 / 0x4939E0: refreshControl of the controls
// showing the option (1143, 1144, 1409, 1233 / 1234).
void onVolumeStart(med::ConfigEntry*) { med::host().refreshControl(1143); }
void onVolumeEnd(med::ConfigEntry*) { med::host().refreshControl(1144); }
void onCompand(med::ConfigEntry*) { med::host().refreshControl(1409); }
void onRecord(med::ConfigEntry*)
{
    med::host().refreshControl(1233);
    med::host().refreshControl(1234);
}

} // namespace

MED_UI_STARTUP(61)
{
    med::Config::setOnChange(1922, onWorkspaceFactor);
    med::Config::setOnChange(1923, onWorkspaceAdjust);
    med::Config::setOnChange(1921, onWorkspaceSamples);
    for (int id : {1929, 1930, 1931, 1932})
        med::Config::setOnChange(id, onChord);
    med::Config::setOnChange(1908, onDisplay);
    med::Config::setOnChange(1909, onDisplay);
    med::Config::setOnChange(1901, onVolumeStart);
    med::Config::setOnChange(1902, onVolumeEnd);
    med::Config::setOnChange(1947, onCompand);
    for (int id : {1939, 1940, 1941})
        med::Config::setOnChange(id, onRecord);
    ui::OnRefreshControl([](int id, bool) {
        for (SEDDlg* d : openDialogs())
            d->Refresh(id);
    });
}

} // namespace sampleed
