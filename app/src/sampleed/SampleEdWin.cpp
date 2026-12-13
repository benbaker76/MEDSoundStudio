#include "sampleed/SampleEdWin.h"

#include "App.h"
#include "Commands.h"
#include "FileDialogs.h"
#include "LangStrings.h"
#include "dialogs/MessageBox.h"
#include "panels/Panels.h"
#include "sampleed/SEDDialogs.h"
#include "sampleed/SampleRecorder.h"
#include "ui/HostEvents.h"
#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/EditOps.h>
#include <med/Errors.h>
#include <med/Host.h>
#include <med/Mixer.h>
#include <med/Player.h>
#include <med/Sample.h>
#include <med/SampleOps.h>
#include <med/Song.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>

namespace sampleed {

bool g_sedZoomRangeMode = false;   // 0xDC87B4

namespace {

SampleEdWin* g_sampleEdWin = nullptr;           // 0xDC87A8
std::unique_ptr<SampleEdWin> g_window;          // the panel's window while it is shown
std::unique_ptr<SampleRecorder> g_recorder;     // a recording in progress (recordSample's wait loop)
int32_t g_loopClipStart = 0;                    // 0xDC87AC "Snapshot Loop"
int32_t g_loopClipLength = 0;                   // 0xDC87B0

const SampleEdUi& Ui() { return (*TheApp().ui)->global<SampleEdUi>(); }

med::Song* song() { return med::app().curSong.get(); }

template <typename... A>
std::string format(int stringId, A... args)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, strings::Get(stringId).c_str(), args...);
    return buf;
}

std::string str(int id) { return strings::Get(id); }

// The current instrument's playback rate (Instrument::defaultFreqOrDefault 0x4345B0).
int playFreq(const med::Instrument* ins) { return ins ? ins->playFreq() : 22050; }

med::Player* player() { return med::app().player.get(); }

// MED's instrument file requester (FileReq file type 3, "Load Instrument").
const std::vector<files::Filter> kInstrumentFilters = {
    {"Instruments", "wav;aif;aiff;snd;iff;svx;8svx;maud;mp3;oms;raw"},
    {"All Files", "*"},
};

// SampleEdWin::onSaveSampleAs's format tables (on the stack): [0] the
// requester's file type, [1..] Song::saveSample's format per filter. The
// filters' files: 0 WAV, 1 AIFF, 2 MAUD, 3 8SVX, 4 raw unsigned, 5 raw
// signed, 6 / 7 all files (nothing written).
constexpr int kMono8[8] = {4, 0, 1, 2, 3, 5, 4, 6};
constexpr int kMono16[8] = {5, 0, 1, 2, 5, 6, 0, 0};
constexpr int kStereo8[8] = {6, 0, 1, 2, 3, 6, 0, 0};
constexpr int kStereo16[8] = {7, 0, 1, 2, 6, 0, 0, 0};

files::Filter formatFilter(int format)
{
    switch (format) {
    case 0: return {str(667), "wav"};
    case 1: return {str(668), "aif;snd"};
    case 2: return {str(670), "maud"};
    case 3: return {str(669), "svx;iff"};
    case 4: return {str(673), "raw"};
    case 5: return {str(672), "raw"};
    default: return {str(666), "*"};
    }
}

// FileReq::setFileNameSanitized (0x461230): characters a file name cannot have become '_'.
std::string sanitizeName(const std::string& name)
{
    std::string s = name;
    for (char& c : s)
        if (std::strchr("\\/:*?\"<>|", c) || static_cast<unsigned char>(c) < 32)
            c = '_';
    return s.empty() ? std::string("sample") : s;
}

// The format of a chosen file: SDL's requester does not say which filter
// was used (FileReq::getFilterIndex), so the extension decides among the
// table's formats; none: the first (FileReq::addDefaultExtension).
int formatForPath(const std::string& path, const int* table, std::string& fixedPath)
{
    fixedPath = path;
    std::string ext;
    const size_t dot = path.find_last_of('.');
    const size_t slash = path.find_last_of("/\\");
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash))
        ext = path.substr(dot + 1);
    for (char& c : ext)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    for (int i = 1; i < 8; i++) {
        const int f = table[i];
        if (f > 5)
            break;
        const std::string pats = formatFilter(f).pattern;
        size_t p = 0;
        while (p <= pats.size()) {
            const size_t e = std::min(pats.find(';', p), pats.size());
            if (pats.substr(p, e - p) == ext)
                return f;
            p = e + 1;
        }
    }
    fixedPath += "." + formatFilter(table[1]).pattern.substr(0, formatFilter(table[1]).pattern.find(';'));
    return table[1];
}

void showError(const med::OM_Error& e)
{
    if (e.showsMessage())
        med::host().messageBox(e.message(), med::loadStr(e.captionId()), med::MsgBoxButtons::Ok);
}

} // namespace

// 0x434E40 app_notifySongModified: the first edit marks the song modified
// (0x8101 with lParam 1 to the main window).
void NotifySongModified()
{
    med::AppState& a = med::app();
    if (!a.modified) {
        a.modified = true;
        med::host().notify(med::MainMsg::SongChanged, 0, 1);
    }
}

// 0x497600: the view, the work sample and the undo stacks (undo count from
// SampleUndoCount, g_cfgSampleUndoCount: the history's default), then
// g_sampleEdWin; MED also registered NoteAndFreqClass here (the framework's).
SampleEdWin::SampleEdWin() : view_(this)
{
    g_sampleEdWin = this;
}

// 0x497720: the song's back pointer (Song+10376) is the host's routing here.
SampleEdWin::~SampleEdWin()
{
    g_recorder.reset();
    if (g_sampleEdWin == this)
        g_sampleEdWin = nullptr;
    view_.Destroy();
}

// 0x491BA0
SampleEdWin* SampleEdWin::GetInstance()
{
    return g_sampleEdWin;
}

// 0x494340: the title (string 402), the window (570 x 250 at 50, 50; a
// panel here), the toolbar with its labelled fields (strings 409 / 410 /
// 412: edits 105..107 subclassed for 0x810A / 0x810B, NoteAndFreq 108),
// the status bar (parts 130 / 225 / 380 / rest) and the view between them.
void SampleEdWin::Create()
{
    song_ = song();
    UpdateTitle(true);
    Ui().set_length_label(slint::SharedString(str(409)));
    Ui().set_range_label(slint::SharedString(str(410)));
    Ui().set_rate_label(slint::SharedString(str(412)));
    view_.Create();
}

// 0x491C80
void SampleEdWin::UpdateTitle(bool apply)
{
    const std::string name = (instr_ && cur_) ? instr_->name : str(404);
    const med::Song* s = song();
    const long number = s ? long(s->curInstrument) + 1 : 0;
    title_ = format(402, number, name.c_str());
    if (apply)
        Ui().set_title(slint::SharedString(title_));
}

// 0x491D50: TB_AUTOSIZE, the status bar's WM_SIZE and the view between
// them; the panel's Slint layout does this.
void SampleEdWin::OnSize() {}

// 0x491DB0
void SampleEdWin::UpdateStatusBar()
{
    if (song() && cur_) {
        const std::string bits = str(cur_->is16Bit ? 416 : 415);
        const std::string chans = str(cur_->numChannels() == 2 ? 414 : 413);
        char buf[80];
        std::snprintf(buf, sizeof buf, "%s %s", chans.c_str(), bits.c_str());
        setStatus(1, buf);
    } else {
        setStatus(1, str(404));
    }
    const med::Sample& clip = med::app().sampleClipboard;
    if (clip.length()) {
        // MED always says 16-bit here (string 416)
        const std::string chans = str(clip.numChannels() == 2 ? 414 : 413);
        setStatus(2, format(417, chans.c_str(), str(416).c_str(), long(clip.length())));
    } else {
        setStatus(2, str(418));
    }
}

// 0x491F70
void SampleEdWin::SetStatusText(const char* s)
{
    setStatus(3, s ? s : "");
}

// 0x492220: vfunc +104(1), the window's close.
void SampleEdWin::Redraw()
{
    panels::Show(panels::Id::SampleEditor, false);
}

// 0x494BB0
void SampleEdWin::DebugDump(const char* label) const
{
    med::debugTrace("%s: inum=%d, instr(%d), samp(%d), undos=%d, redos=%d\n", label, instrIdx_,
                    instr_ ? instr_->uniqueId : -1, cur_ ? cur_->uniqueId : -1, int(history_.undoSize()),
                    int(history_.redoSize()));
}

// 0x492890: start clamped to 0..length, end + 1 kept at least at the start
// (the end is stored one past, as MED did), channels reset; 0x505.
void SampleEdWin::ClampRange()
{
    if (!cur_)
        return;
    med::SampleSelection& sel = view_.sel;
    int start = sel.start;
    const int len = cur_->length();
    int end = sel.end + 1;
    if (start > len)
        start = len;
    if (start < 0)
        start = 0;
    if (end < start)
        end = start;
    sel.start = start;
    sel.end = end;
    sel.chFirst = 0;
    sel.chLast = 0;
    WndProc(SEW_RANGE_EDITS, 1, 1);
}

// ---- messages -------------------------------------------------------------

void SampleEdWin::selectInstrument(bool replaced, int idx)
{
    SetStatusText("");
    med::Song* s = song();
    song_ = s;
    if (s && idx >= 0 && idx < med::MaxInstruments) {
        instrIdx_ = idx;
        instr_ = s->instrument(unsigned(idx));
        cur_ = s->sample(idx);
        if (cur_ && (!cur_->data || cur_->length() == 0))
            cur_ = nullptr;
        view_.SetSampleHolder(replaced);
        setLengthText(cur_ ? cur_->length() : 0);
        enableFields(true, cur_ != nullptr, true);
        if (!cur_)
            WndProc(SEW_VIEW_SIZE, 0, 0);
        UpdateTitle(true);
        if (cur_ && cur_->data->loopEnd - cur_->data->loopStart >= 3)
            view_.DrawLoopMarkers(cur_->data->loopStart, cur_->data->loopEnd);
        else
            view_.DrawLoopMarkers(0, 0);
        setRateText(instr_ ? instr_->getDefaultFreq() : 0);
        setRangeEdits(true, true);
        UpdateStatusBar();
        DebugDump("Changed sample");
        g_sedZoomRangeMode = false;   // TB_CHECKBUTTON 40168 off
    } else {
        cur_ = nullptr;
        instr_ = nullptr;
        setLengthText(0);
        enableFields(false, false, false);
        WndProc(SEW_VIEW_SIZE, 0, 0);
        view_.SetSampleHolder(false);
        UpdateTitle(true);
        UpdateStatusBar();
    }
    refreshCommands();
}

// 0x496170
intptr_t SampleEdWin::WndProc(uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    switch (msg) {
    case SEW_EDIT_CANCEL:
        if (wParam == 105)
            setLengthText(cur_ ? cur_->length() : 0);
        return 0;
    case SEW_EDIT_COMMIT:
        OnCommand(int(wParam & 0xFFFF));
        return 0;
    case SEW_SELECT_INSTRUMENT:
    case SEW_SAMPLE_REPLACED:
        if (song())
            selectInstrument(msg == SEW_SAMPLE_REPLACED, int(lParam));
        else
            selectInstrument(false, -1);
        return 0;
    case SEW_LOOP_CHANGED:
        if (lParam >= 3)
            view_.DrawLoopMarkers(int(wParam), int(wParam) + int(lParam));
        else
            view_.DrawLoopMarkers(0, 0);
        return 0;
    case SEW_LOOP_DRAGGED: {
        med::Song* s = song();
        if (!s || !cur_)
            return 0;
        int v = int(lParam);
        {
            std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
            const med::SampleData& d = *cur_->data;
            if (wParam) {
                if (v < d.loopStart + 3)
                    v = d.loopStart + 3;
                v -= d.loopStart;
                s->setCurrentSampleLoopLength(v);
            } else {
                if (v > d.loopEnd - 3)
                    v = d.loopEnd - 3;
                if (v < 0)
                    v = 0;
                s->setCurrentSampleLoopStart(v, true);
            }
        }
        const med::SampleData& d = *cur_->data;
        // the markers follow at once (MED: Song's 0x501 by SendMessage)
        view_.DrawLoopMarkers(d.loopStart, d.loopEnd);
        SetStatusText(format(436, long(d.loopStart), long(d.loopEnd - d.loopStart)).c_str());
        return 0;
    }
    case SEW_FREEHAND_OFF:
        g_sedZoomRangeMode = false;
        refreshCommands();
        return 0;
    case SEW_RANGE_EDITS:
        setRangeEdits(wParam != 0, lParam != 0);
        return 0;
    case SEW_VIEW_SIZE:
        setStatus(0, format(411, long(cur_ ? view_.viewLen : 0)));
        return 0;
    case SEW_DEFAULT_FREQ:
        setRateText(int(lParam));
        return 0;
    case SEW_PLAY_MARKER:
        if (cur_ && wParam == reinterpret_cast<uintptr_t>(cur_->data.get()) && wParam)
            view_.DrawPlayPos(int(lParam));
        else
            view_.DrawPlayPos(-1);
        return 0;
    case SEW_STATUS_TEXT:
        SetStatusText(reinterpret_cast<const char*>(lParam));
        return 0;
    default:
        return 0;
    }
}

void SampleEdWin::Sync()
{
    med::Song* s = song();
    if (s != song_) {
        WndProc(SEW_SELECT_INSTRUMENT, 0, s ? s->curInstrument : 0);
        return;
    }
    // the song took the sample away or replaced it without telling the window
    if (s && instrIdx_ >= 0 && instrIdx_ < med::MaxInstruments) {
        med::Sample* now = s->sample(instrIdx_);
        if (now && (!now->data || now->length() == 0))
            now = nullptr;
        if (now != cur_)
            WndProc(SEW_SAMPLE_REPLACED, 0, instrIdx_);
    }
}

bool SampleEdWin::Stale() const
{
    med::Song* s = song();
    if (s != song_)
        return true;
    if (!s || instrIdx_ < 0 || instrIdx_ >= med::MaxInstruments)
        return cur_ != nullptr;
    med::Sample* now = s->sample(instrIdx_);
    if (now && (!now->data || now->length() == 0))
        now = nullptr;
    return now != cur_;
}

// ---- commands ---------------------------------------------------------------

// 0x49BEC0
bool SampleEdWin::OnCommand(int id)
{
    Sync();
    if (cur_) {
        switch (id) {
        case 40116: Redraw(); return true;
        case 40117: RunNewSampleDlg(); return true;
        case 40118: case 113: OnSaveSample(); return true;
        case 40119: OnClearInstrument(); return true;
        case 40120: case 40161: Cut(); return true;
        case 40121: case 40162: CopyRangeToClipboard(); return true;
        case 40122: case 40163: PasteInsert(); return true;
        case 40123: PasteReplace(); return true;
        case 40125: case 40167: EraseRange(); return true;
        case 40126: SelectAll(); return true;
        case 40127: CutRange(0, view_.sel.start, false); return true;
        case 40128: EraseToEnd(); return true;
        case 40129: case 40164: SilenceRange(); return true;
        case 40130: case 40166: ReverseRange(); return true;
        case 40131: case 40165: InvertRange(); return true;
        case 40132: CropToSelection(); return true;
        case 40133: TrimSilence(); return true;
        case 40134: RunAdjustDcDlg(); return true;
        case 40135: RemoveDC(); return true;
        case 40136: PlayClipboard(); return true;
        case 40137: SwapWithClipboard(); return true;
        case 40138: ClipboardToMono(); return true;
        case 40139: RunWorkspaceDlg(); return true;
        case 40140: PlayCopyBuffer(); return true;
        case 40141: ToggleSign(); return true;
        case 40142: RunVolumeDlg(); return true;
        case 40143: RunPitchChangeDlg(); return true;
        case 40144: RunMixDlg(); return true;
        case 40145: RunFilterDlg(); return true;
        case 40146: RunEchoDlg(); return true;
        case 40147: RunCreateNoiseDlg(); return true;
        case 40148: RunCreateChordDlg(); return true;
        case 40149: ZoomToLoop(); return true;
        case 40150: CopyLoop(); return true;
        case 40151: PasteLoop(); return true;
        case 40152: LoopRange(); return true;
        case 40153: LoopView(); return true;
        case 40154: LoopAll(); return true;
        case 40155: LoopStartNextZeroEndPrevZero(); return true;
        case 40156: LoopEndNextZeroStartPrevZero(); return true;
        case 40157: PlayLoop(); return true;
        case 40158: SelectLoop(); return true;
        case 40159: DeleteBeforeLoop(); return true;
        case 40160: DeleteAfterLoop(); return true;
        case 40168: ToggleRangeZoom(); return true;
        case 40170: PlayView(); return true;
        case 40171: PlayRange(); return true;
        case 40174: ZoomIn(); return true;
        case 40175: ZoomOut(); return true;
        case 40176: ZoomToRange(); return true;
        case 40177: ShowAll(); return true;
        case 40178: SelectView(); return true;
        case 40179: CopyToClipboard(); return true;
        case 40180: ReplaceWithClipboard(); return true;
        case 40181: RunSettingsDlg(); return true;
        case 40182: case 114: OnSaveSampleAs(); return true;
        case 40183: case 40184: RunRecordDlg(); return true;
        case 40241: CopyRangeStartAsOffsetCmd(); return true;
        case 40248: RunTimeStretchDlg(); return true;
        case 40250: RunComprExpDlg(); return true;
        case 40281: Undo(); return true;
        case 40282: Redo(); return true;
        case 40029: StopPlay(); return true;
        case 105: OnLengthEdit(); return true;
        case 106: OnRangeStartEdited(); return true;
        case 107: OnRangeEndEdited(); return true;
        case 108: OnNoteFreqChanged(); return true;
        default: return false;
        }
    }
    // no sample: what makes one, and the window's own
    switch (id) {
    case 40116: Redraw(); return true;
    case 105: OnLengthEdit(); return true;
    case 113: case 40118: OnSaveSample(); return true;
    case 40029: StopPlay(); return true;
    case 40117: RunNewSampleDlg(); return true;
    case 40180: ReplaceWithClipboard(); return true;
    case 40181: RunSettingsDlg(); return true;
    case 40183: case 40184: RunRecordDlg(); return true;
    default: return false;
    }
}

// 0x494630: per popup of MENU 127 (File, Edit, Tools, Effects, Loop,
// Settings) what needs a sample; undo / redo by the stacks. The toolbar's
// buttons follow onCommand: those it ran without a sample stay enabled.
bool SampleEdWin::CommandEnabled(int id) const
{
    switch (id) {
    case 40281: return CanUndo();
    case 40282: return CanRedo();
    case 40116: case 40117: case 40118: case 40184: case 40181:   // File, Settings
    case 113: case 40183: case 40180:                             // toolbar
        return true;
    default:
        return cur_ != nullptr;
    }
}

// 0x49BA50
bool SampleEdWin::OnKeyDown(int vk, bool shift, bool control, bool alt)
{
    Sync();
    switch (vk) {
    case 0x25:   // VK_LEFT
        if (!shift && !control && !alt) {
            view_.SetView(view_.viewStart - view_.viewLen / 16, view_.viewLen, false);
            return true;
        }
        break;
    case 0x27:   // VK_RIGHT
        if (!shift && !control && !alt) {
            view_.SetView(view_.viewStart + view_.viewLen / 16, view_.viewLen, false);
            return true;
        }
        break;
    case 0x2E:   // VK_DELETE
        CutRange(view_.sel.start, view_.sel.end + 1, false);
        return true;
    default:
        if (control)
            return true;
        break;
    }
    // to the main window
    return false;
}

// 0x49BB50
bool SampleEdWin::OnChar(int ch)
{
    Sync();
    switch (ch) {
    case 0x01: if (cur_) SelectAll(); return true;              // ^A
    case 0x03: if (cur_) CopyRangeToClipboard(); return true;   // ^C
    case 0x0E: RunNewSampleDlg(); return true;                  // ^N
    case 0x0F: OnSaveSample(); return true;                     // ^O (load)
    case 0x12: RunRecordDlg(); return true;                     // ^R
    case 0x13: if (cur_) OnSaveSampleAs(); return true;         // ^S
    case 0x16: if (cur_) PasteInsert(); return true;            // ^V
    case 0x18: if (cur_) CutRange(view_.sel.start, view_.sel.end + 1, true); return true;   // ^X
    case 0x19: if (cur_) Redo(); return true;                   // ^Y
    case 0x1A: if (cur_) Undo(); return true;                   // ^Z
    default: return false;                                      // WM_CHAR to the main window
    }
}

// ---- File -------------------------------------------------------------------

// 0x491FB0: FileReq::requestLoad("Load Instrument", type 3), then
// Song::loadInstrumentFile into the current instrument.
void SampleEdWin::OnSaveSample()
{
    if (!song())
        return;
    files::Open(kInstrumentFilters, [](const std::string& path) {
        med::Song* s = song();
        if (!path.empty() && s) {
            try {
                std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
                s->loadInstrumentFile(unsigned(s->curInstrument), path, false);
            } catch (const med::OM_Error& e) {
                showError(e);
            }
        }
        NotifySongModified();
    });
}

// 0x492020: the format table by channels and width, the save requester
// ("Save Instrument As", 211) named after the instrument, Song::saveSample.
// (MED's unregistered-copy check, app_hasAltRegName / string 651, is gone.)
void SampleEdWin::OnSaveSampleAs()
{
    if (!cur_ || !instr_)
        return;
    const int* table = cur_->numChannels() == 2 ? (cur_->is16Bit ? kStereo16 : kStereo8)
                                                : (cur_->is16Bit ? kMono16 : kMono8);
    std::vector<files::Filter> filters;
    for (int i = 1; i < 8; i++) {
        filters.push_back(formatFilter(table[i]));
        if (table[i] > 5)
            break;
    }
    const int instr = instrIdx_;
    files::Save(filters, sanitizeName(instr_->name), [table, instr](const std::string& chosen) {
        med::Song* s = song();
        if (chosen.empty() || !s)
            return;
        std::string path;
        const int format = formatForPath(chosen, table, path);
        try {
            std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
            s->saveSample(unsigned(s->curInstrument), path, format);
        } catch (const med::OM_Error& e) {
            showError(e);
        }
        (void)instr;
        NotifySongModified();
    });
}

// 0x4921F0
void SampleEdWin::OnClearInstrument()
{
    med::Song* s = song();
    if (!s)
        return;
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->deleteInstrument(instrIdx_);
    }
    NotifySongModified();
    Sync();
}

// 0x494C00
void SampleEdWin::RunNewSampleDlg()
{
    auto dlg = MakeNewDlg();
    dlg->onClosed = [](int) { NotifySongModified(); };
    ui::Dialog::Show(std::move(dlg));
}

// 0x495540
void SampleEdWin::RunRecordDlg()
{
    auto dlg = MakeRecordDlg();
    dlg->SetModal(false);
    ui::Dialog::Show(std::move(dlg));
}

// 0x496DE0 sampleEd_createNewSample (SEDNewDlg's OK): the current slot gets
// a new sample of Config 1935 frames, 1936 stereo, 1937 16-bit.
void SampleEdCreateNewSample()
{
    med::Song* s = song();
    if (!s)
        return;
    std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
    s->removeInstrumentSample(s->curInstrument);
    auto n = std::make_unique<med::Sample>();
    n->is16Bit = med::Config::getValue(1937) > 0;
    n->setChannels((med::Config::getValue(1936) > 0) + 1);
    n->resize(med::Config::getValue(1935), true);
    s->setInstrumentSample(s->curInstrument, std::move(n));
}

// ---- the undo bracket ---------------------------------------------------------

// 0x4970F0: a slot without a sample gets one first (setOrCreateSample of a
// new, empty Sample); the outermost operation copies the current sample to
// the work sample (the history traces "Operation starting...").
void SampleEdWin::BeginOperation()
{
    if (!cur_) {
        med::Sample fresh;
        SetOrCreateSample(fresh);
    }
    if (cur_)
        history_.beginOperation(*cur_);
    NotifySongModified();
}

// 0x497B30: the outermost end pushes the current sample as an undo step and
// commits the work sample.
void SampleEdWin::EndOperation()
{
    if (!cur_) {
        history_.abortOperation();
        return;
    }
    if (history_.endOperation(*cur_))
        SetOrCreateSample(history_.work());
    refreshCommands();
}

// 0x496070
void SampleEdWin::SetOrCreateSample(const med::Sample& s)
{
    med::Song* sg = song();
    {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        if (cur_) {
            *cur_ = s;
        } else if (sg) {
            // new id, s's width, s's data shared; then the New Sample options
            auto n = std::make_unique<med::Sample>(s);
            n->is16Bit = med::Config::getValue(1937) > 0;
            n->setChannels((med::Config::getValue(1936) > 0) + 1);
            n->resize(med::Config::getValue(1935), true);
            cur_ = n.get();
            sg->setInstrumentSample(instrIdx_, std::move(n));
        }
    }
    WndProc(SEW_SAMPLE_REPLACED, 0, instrIdx_);
}

// 0x497BA0
void SampleEdWin::DoUndo()
{
    if (cur_ && history_.canUndo()) {
        {
            std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
            history_.undo(*cur_);
        }
        WndProc(SEW_SAMPLE_REPLACED, 0, instrIdx_);
    }
    DebugDump("After undo");
}

// 0x497C30
void SampleEdWin::DoRedo()
{
    if (cur_ && history_.canRedo()) {
        {
            std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
            history_.redo(*cur_);
        }
        WndProc(SEW_SAMPLE_REPLACED, 0, instrIdx_);
    }
    DebugDump("After redo");
}

// 0x497CF0
void SampleEdWin::Undo()
{
    if (cur_ && history_.canUndo()) {
        DoUndo();
        view_.DrawWaveform();
        refreshCommands();
    }
}

// 0x497D20
void SampleEdWin::Redo()
{
    if (cur_ && history_.canRedo()) {
        DoRedo();
        view_.DrawWaveform();
        refreshCommands();
    }
}

// 0x494300
bool SampleEdWin::CanUndo() const
{
    return cur_ && history_.canUndo();
}

// 0x494320
bool SampleEdWin::CanRedo() const
{
    return cur_ && history_.canRedo();
}

// ---- Edit -------------------------------------------------------------------

// 0x498040
void SampleEdWin::Cut()
{
    CutRange(view_.sel.start, view_.sel.end + 1, true);
}

// 0x4981A0
void SampleEdWin::EraseRange()
{
    CutRange(view_.sel.start, view_.sel.end + 1, false);
}

// 0x4981D0
void SampleEdWin::EraseToEnd()
{
    if (cur_)
        CutRange(view_.sel.start, cur_->length() - 1, false);
}

// 0x492240: both channels when stereo.
void SampleEdWin::SelectAll()
{
    if (!cur_)
        return;
    med::SampleSelection& sel = view_.sel;
    sel.end = cur_->length() - 1;
    sel.start = 0;
    sel.chFirst = 0;
    sel.chLast = cur_->numChannels() == 2;
    view_.DrawWaveform();
    WndProc(SEW_RANGE_EDITS, 1, 1);
}

// 0x498580
void SampleEdWin::CropToSelection()
{
    if (view_.sel.end - view_.sel.start + 1 > 1)
        CropTo(view_.sel.start, view_.sel.end + 1);
}

// 0x496650
void SampleEdWin::CopyRangeToClipboard()
{
    if (!cur_)
        return;
    med::SampleOps::copyRange(*cur_, view_.sel, med::app().sampleClipboard);
    UpdateStatusBar();
    refreshCommands();
}

// 0x494C80
void SampleEdWin::RunAdjustDcDlg()
{
    auto dlg = MakeAdjustDCDlg();
    dlg->SetModal(false);
    ui::Dialog::Show(std::move(dlg));
}

// 0x4929E0
int SampleEdWin::GetRangeDcOffset() const
{
    if (!cur_)
        return 0;
    return med::SampleOps::rangeDcOffset(*cur_, view_.sel);
}

// ---- Tools ------------------------------------------------------------------

// 0x494D00: a temporary Sample sharing the clipboard's data (a new id) at
// the instrument's rate, once.
void SampleEdWin::PlayClipboard()
{
    const med::Sample& clip = med::app().sampleClipboard;
    med::Song* s = song();
    if (!clip.length() || !s || !player())
        return;
    med::Sample tmp(clip);
    player()->playSamplePreview(s, 0, tmp, playFreq(instr_), 0, unsigned(tmp.length()), false);
}

// 0x4966F0: "Discard Copy Buffer" (string 441): the clipboard resized to no frames.
void SampleEdWin::ClipboardToMono()
{
    med::app().sampleClipboard.resize(0, true);
    UpdateStatusBar();
    SetStatusText(str(441).c_str());
    refreshCommands();
}

// 0x494DE0
void SampleEdWin::RunWorkspaceDlg()
{
    ui::Dialog::Show(MakeWorkspaceDlg());
}

// 0x492290: the tuning tone (g_sampleCopyBuffer, MED's 8-frame sine) on
// channel 1, looped, at the instrument's rate.
void SampleEdWin::PlayCopyBuffer()
{
    med::Song* s = song();
    med::Sample& tone = med::app().sampleCopyBuffer;
    if (!s || !player() || !tone.length())
        return;
    player()->playSamplePreview(s, 1, tone, playFreq(instr_), 0, unsigned(tone.length()), true);
}

// 0x4922E0: a 1 x 1 range block holding command 19 (sample offset) with the
// selection's start / 256 as its argument, as the tracker's range clipboard.
void SampleEdWin::CopyRangeStartAsOffsetCmd()
{
    med::EditOps* ops = med::app().editOps.get();
    if (!ops)
        return;
    auto block = std::make_unique<med::Block>(1, 1, 1);
    const int32_t start = view_.sel.start;
    const int16_t v8 = int16_t(start >> 8);
    med::CmdCell& cell = block->cmd(0, 0, 0);
    cell.cmd = 0x19;
    cell.arg1 = uint8_t(uint16_t(v8) >> 8);
    cell.arg2 = uint8_t(start >> 8);
    ops->rangeBuffer = std::move(block);
    ops->rangeModeSrc = 2;
}

// 0x495440: the clipboard shares the whole sample.
void SampleEdWin::CopyToClipboard()
{
    if (!cur_)
        return;
    if (cur_ != &med::app().sampleClipboard)
        med::app().sampleClipboard = *cur_;
    UpdateStatusBar();
    refreshCommands();
}

// ---- Effects ------------------------------------------------------------------

namespace {
void showModeless(std::unique_ptr<SEDDlg> dlg)
{
    dlg->SetModal(false);
    ui::Dialog::Show(std::move(dlg));
}
} // namespace

void SampleEdWin::RunVolumeDlg() { showModeless(MakeVolumeDlg()); }          // 0x494E50
void SampleEdWin::RunPitchChangeDlg() { showModeless(MakePitchChgDlg()); }   // 0x494ED0
void SampleEdWin::RunMixDlg() { showModeless(MakeMixDlg()); }                // 0x494F50
void SampleEdWin::RunFilterDlg() { showModeless(MakeFilterDlg()); }          // 0x494FD0
void SampleEdWin::RunEchoDlg() { showModeless(MakeEchoDlg()); }              // 0x495050
void SampleEdWin::RunCreateNoiseDlg() { showModeless(MakeCreateNoiseDlg()); }   // 0x4950D0
void SampleEdWin::RunCreateChordDlg() { showModeless(MakeCreateChordDlg()); }   // 0x495150
void SampleEdWin::RunComprExpDlg() { showModeless(MakeComprExpDlg()); }      // 0x4951D0
void SampleEdWin::RunTimeStretchDlg() { showModeless(MakeTimeStretchDlg()); }   // 0x495250
void SampleEdWin::RunSettingsDlg() { showModeless(MakeSettingsDlg()); }      // 0x4952D0

// 0x492BC0: strings 454 (status) / 453 (MED's progress window, which this
// runs without: the search is synchronous).
int SampleEdWin::FindBestPeriod()
{
    if (!cur_)
        return 0;
    SetStatusText(str(454).c_str());
    const int best = med::SampleOps::findBestPeriod(*cur_, {});
    SetStatusText("");
    return best;
}

// ---- Loop -------------------------------------------------------------------

// 0x4923B0: the loop and a tenth either side.
void SampleEdWin::ZoomToLoop()
{
    const med::SampleData& d = *cur_->data;
    const int len = d.loopEnd - d.loopStart;
    if (len >= 3)
        view_.SetView(d.loopStart - len / 10, len + len / 5, false);
}

// 0x492400
void SampleEdWin::PlayLoop()
{
    const med::SampleData& d = *cur_->data;
    const int len = d.loopEnd - d.loopStart;
    if (len >= 3 && player())
        player()->playSamplePreview(song(), 0, *cur_, playFreq(instr_), unsigned(d.loopStart), unsigned(len), true);
}

// 0x492450
void SampleEdWin::CopyLoop()
{
    const med::SampleData& d = *cur_->data;
    if (d.loopEnd - d.loopStart > 3) {
        g_loopClipStart = d.loopStart;
        g_loopClipLength = d.loopEnd - d.loopStart;
    }
}

namespace {
void setLoop(int instr, int start, int len)
{
    if (med::Song* s = song()) {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->setSampleLoop(unsigned(instr), start, len, true);
    }
}
void setLoopStart(int start)
{
    if (med::Song* s = song()) {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->setSampleLoopStart(unsigned(s->curInstrument), start, true);
    }
}
void setLoopLength(int len)
{
    if (med::Song* s = song()) {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->setSampleLoopLength(unsigned(s->curInstrument), len);
    }
}
} // namespace

// 0x492490
void SampleEdWin::PasteLoop()
{
    setLoop(instrIdx_, g_loopClipStart, g_loopClipLength);
}

// 0x4924C0
void SampleEdWin::LoopRange()
{
    if (view_.sel.end - view_.sel.start + 1 > 2)
        setLoop(instrIdx_, view_.sel.start, view_.sel.end - view_.sel.start + 1);
}

// 0x492500
void SampleEdWin::LoopView()
{
    setLoop(instrIdx_, view_.viewStart, view_.viewLen);
}

// 0x492530
void SampleEdWin::LoopAll()
{
    setLoop(instrIdx_, 0, cur_->length());
}

// 0x492560: (Song's current instrument, as MED)
void SampleEdWin::LoopPointToPrevZero(bool end)
{
    const int loopStart = cur_->data->loopStart;
    const int v = med::SampleOps::loopPointToPrevZero(*cur_, end);
    if (end)
        setLoopLength(v - loopStart);
    else
        setLoopStart(v);
}

// 0x492600
void SampleEdWin::LoopPointToNextZero(bool end)
{
    const int loopStart = cur_->data->loopStart;
    const int v = med::SampleOps::loopPointToNextZero(*cur_, end);
    if (end)
        setLoopLength(v - loopStart);
    else
        setLoopStart(v);
}

// 0x4926B0: the start to the next zero frame of channel 0, then the end
// back to the previous one.
void SampleEdWin::LoopStartNextZeroEndPrevZero()
{
    const med::SampleData& d = *cur_->data;
    int v = d.loopStart;
    const int len = d.length;
    const int16_t* ch0 = d.channel(0);
    do
        ++v;
    while (v < len && ch0[v]);
    if (v >= len)
        v = len - 1;
    setLoopStart(v);
    LoopPointToPrevZero(true);
}

// 0x492700: the end to the next zero, then the start back to the previous one.
void SampleEdWin::LoopEndNextZeroStartPrevZero()
{
    LoopPointToNextZero(true);
    const med::SampleData& d = *cur_->data;
    int v = d.loopStart;
    if (v > 1) {
        const int16_t* p = d.channel(0) + v;
        do {
            --p;
            --v;
        } while (*p && v > 1);
    }
    setLoopStart(v);
}

// 0x495350
void SampleEdWin::SelectLoop()
{
    const med::SampleData& d = *cur_->data;
    if (d.loopEnd - d.loopStart > 2) {
        med::SampleSelection& sel = view_.sel;
        sel.end = d.loopEnd;
        sel.start = d.loopStart;
        sel.chFirst = 0;
        sel.chLast = d.numChannels == 2;
        ClampRange();
        view_.DrawWaveform();
        WndProc(SEW_RANGE_EDITS, 1, 1);
    }
}

// 0x4989A0
void SampleEdWin::DeleteBeforeLoop()
{
    const med::SampleData& d = *cur_->data;
    if (d.loopEnd - d.loopStart > 3 && d.loopStart)
        CutRange(0, d.loopStart - 1, false);
}

// 0x4989D0
void SampleEdWin::DeleteAfterLoop()
{
    const med::SampleData& d = *cur_->data;
    if (d.loopEnd > 2 && d.length > d.loopEnd)
        CutRange(d.loopEnd, d.length, false);
}

// ---- view / play ------------------------------------------------------------

// 0x492750
void SampleEdWin::ZoomIn()
{
    if (cur_)
        view_.SetView(view_.viewStart + view_.viewLen / 4, view_.viewLen / 2, false);
}

// 0x492780
void SampleEdWin::ZoomOut()
{
    if (cur_)
        view_.SetView(view_.viewStart - view_.viewLen / 2, 2 * view_.viewLen, false);
}

// 0x4927B0
void SampleEdWin::ShowAll()
{
    if (cur_)
        view_.SetView(0, cur_->length(), false);
}

// 0x4953C0: the view becomes the selection, which collapses to its start.
void SampleEdWin::ZoomToRange()
{
    if (!cur_)
        return;
    med::SampleSelection& sel = view_.sel;
    const int len = sel.end - sel.start;
    const int start = sel.start;
    sel.start = start;
    sel.end = start;
    sel.chFirst = 0;
    sel.chLast = 0;
    view_.SetView(start, len + 1, true);
    ClampRange();
}

// 0x495400: (MED: end = old start + view length, a bug kept)
void SampleEdWin::SelectView()
{
    if (!cur_)
        return;
    med::SampleSelection& sel = view_.sel;
    const int end = sel.start + view_.viewLen;
    sel.start = view_.viewStart;
    sel.end = end;
    sel.chFirst = 0;
    sel.chLast = 0;
    ClampRange();
    view_.DrawWaveform();
}

// 0x4927D0: the freehand button (TB_ISBUTTONCHECKED 40168); on, the view
// zooms to a frame a pixel round its centre (string 434), off: 435.
void SampleEdWin::ToggleRangeZoom()
{
    g_sedZoomRangeMode = !g_sedZoomRangeMode;
    std::string text;
    if (g_sedZoomRangeMode) {
        const int w = view_.width;
        if (view_.viewLen <= w)
            view_.DrawWaveform();
        else
            view_.SetView(view_.viewStart + view_.viewLen / 2 - w / 2, w, true);
        text = str(434);
    } else {
        view_.DrawWaveform();
        text = str(435);
    }
    SetStatusText(text.c_str());
    refreshCommands();
}

// 0x4928E0
void SampleEdWin::PlayView()
{
    if (cur_ && player())
        player()->playSamplePreview(song(), 0, *cur_, playFreq(instr_), unsigned(view_.viewStart),
                                    unsigned(view_.viewLen), false);
}

// 0x492930
void SampleEdWin::PlayRange()
{
    if (cur_ && player())
        player()->playSamplePreview(song(), 0, *cur_, playFreq(instr_), unsigned(view_.sel.start),
                                    unsigned(view_.sel.end - view_.sel.start + 1), false);
}

// 0x4929C0
void SampleEdWin::StopPlay()
{
    if (med::Player* p = player())
        p->stop();
}

// ---- the toolbar's fields ---------------------------------------------------

// 0x49BCA0: a new length from edit 105: below 2 frames the sample goes;
// otherwise string 408 asks (Yes / No both resize, keeping the frames;
// Cancel leaves it), inside one operation.
void SampleEdWin::OnLengthEdit()
{
    const std::string t(Ui().get_length_text().data(), Ui().get_length_text().size());
    char* endp = nullptr;
    const long v = std::strtol(t.c_str(), &endp, 10);
    const bool ok = endp && endp != t.c_str() && v >= 0;
    med::Song* s = song();
    if (ok && s) {
        const int newLen = int(v);
        if (!cur_ || newLen != cur_->length()) {
            if (newLen < 2) {
                std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
                s->removeInstrumentSample(instrIdx_);
            } else {
                BeginOperation();
                ui::MessageBox(str(408), str(284), ui::MB_YESNOCANCEL, [newLen](int r) {
                    SampleEdWin* w = GetInstance();
                    if (!w)
                        return;
                    if (r == ui::IDYES || r == ui::IDNO)
                        w->History().work().resize(newLen, true);
                    w->EndOperation();
                    w->ClampRange();
                });
                return;
            }
        }
    }
    ClampRange();
}

// 0x4954A0
void SampleEdWin::OnRangeStartEdited()
{
    if (!cur_)
        return;
    const int end = view_.sel.end + 1;
    view_.sel.start = std::atoi(std::string(Ui().get_start_text().data(), Ui().get_start_text().size()).c_str());
    view_.sel.end = end;
    view_.sel.chFirst = 0;
    view_.sel.chLast = 0;
    ClampRange();
    view_.DrawWaveform();
}

// 0x4954F0
void SampleEdWin::OnRangeEndEdited()
{
    if (!cur_)
        return;
    const int start = view_.sel.start;
    const int end = std::atoi(std::string(Ui().get_end_text().data(), Ui().get_end_text().size()).c_str());
    view_.sel.start = start;
    view_.sel.end = end;
    view_.sel.chFirst = 0;
    view_.sel.chLast = 0;
    ClampRange();
    view_.DrawWaveform();
}

// 0x492980: NoteAndFreq 108's frequency (0x503) to the instrument.
void SampleEdWin::OnNoteFreqChanged()
{
    if (!instr_)
        return;
    const int hz = std::atoi(std::string(Ui().get_rate_text().data(), Ui().get_rate_text().size()).c_str());
    std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
    instr_->setDefaultFreq(std::clamp(hz, 0, 65535));
}

// ---- the window side of SampleOps ---------------------------------------------

// 0x497D60
void SampleEdWin::SilenceRange()
{
    BeginOperation();
    med::SampleOps::silenceRange(history_.work(), view_.sel);
    view_.DrawWaveform();
    NotifySongModified();
    EndOperation();
}

// 0x497E50: a crop also ends the loop (Song::setSampleLoopLength 0) and the selection.
void SampleEdWin::CropTo(int start, int end)
{
    BeginOperation();
    if (end > start) {
        if (med::Song* s = song()) {
            std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
            s->setSampleLoopLength(unsigned(instrIdx_), 0);
        }
        med::SampleOps::cropTo(history_.work(), start, end);
        view_.sel = {};
        NotifySongModified();
    }
    EndOperation();
}

// 0x497F00
void SampleEdWin::CutRange(int start, int end, bool toClipboard)
{
    NotifySongModified();
    if (!cur_)
        return;
    int s0 = start < 0 ? 0 : start;
    int e0 = end > cur_->length() ? cur_->length() : end;
    if (e0 - s0 < 2)
        return;
    BeginOperation();
    const med::SampleSelection sel = view_.sel;
    med::SampleOps::cutRange(history_.work(), sel, s0, e0, toClipboard ? &med::app().sampleClipboard : nullptr);
    view_.sel.start = s0;
    view_.sel.end = s0;
    view_.sel.chFirst = 0;
    view_.sel.chLast = 0;
    ClampRange();
    UpdateStatusBar();
    EndOperation();
}

// 0x498060
void SampleEdWin::PasteInsert()
{
    if (!med::app().sampleClipboard.length())
        return;
    BeginOperation();
    if (!med::SampleOps::pasteInsert(history_.work(), view_.sel, med::app().sampleClipboard)) {
        history_.abortOperation();
        return;
    }
    EndOperation();
}

// 0x4980F0
void SampleEdWin::PasteReplace()
{
    if (!med::app().sampleClipboard.length())
        return;
    BeginOperation();
    if (!med::SampleOps::pasteReplace(history_.work(), view_.sel, med::app().sampleClipboard)) {
        history_.abortOperation();
        return;
    }
    EndOperation();
}

namespace {
// The pattern of the range operations: status text, the op, the redraw.
template <typename F>
void rangeOp(SampleEdWin& w, int statusId, F op)
{
    w.BeginOperation();
    if (statusId)
        w.SetStatusText(str(statusId).c_str());
    op();
    w.View().DrawWaveform();
    w.SetStatusText("");
    w.EndOperation();
}
} // namespace

// 0x4981F0
void SampleEdWin::ReverseRange()
{
    rangeOp(*this, 438, [this] { med::SampleOps::reverseRange(history_.work(), *cur_, view_.sel); });
}

// 0x498400
void SampleEdWin::InvertRange()
{
    rangeOp(*this, 439, [this] { med::SampleOps::invertRange(history_.work(), view_.sel); });
}

// 0x4985A0
void SampleEdWin::TrimSilence()
{
    if (!cur_)
        return;
    int start = 0, end = 0;
    if (med::SampleOps::trimSilenceBounds(*cur_, start, end))
        CropTo(start, end);
}

// 0x4986D0
void SampleEdWin::SwapWithClipboard()
{
    if (!med::app().sampleClipboard.length())
        return;
    BeginOperation();
    if (!med::SampleOps::swapWithClipboard(history_.work(), med::app().sampleClipboard)) {
        history_.abortOperation();
        return;
    }
    UpdateStatusBar();
    EndOperation();
}

// 0x498810
void SampleEdWin::ToggleSign()
{
    rangeOp(*this, 440, [this] { med::SampleOps::toggleSign(history_.work(), view_.sel); });
}

// 0x498A00
void SampleEdWin::ReplaceWithClipboard()
{
    if (med::app().sampleClipboard.length() <= 1)
        return;
    BeginOperation();
    if (!med::SampleOps::replaceWithClipboard(history_.work(), med::app().sampleClipboard)) {
        history_.abortOperation();
        return;
    }
    EndOperation();
}

// 0x498AB0
void SampleEdWin::AdjustDC(int offset)
{
    if (!cur_)
        return;
    rangeOp(*this, 442, [this, offset] { med::SampleOps::adjustDC(history_.work(), view_.sel, offset); });
}

// 0x498C30 (Config 1904: the headroom when normalizing)
void SampleEdWin::VolumeRamp(int startPct, int endPct, bool normalize)
{
    if (!cur_)
        return;
    rangeOp(*this, 443, [&] {
        med::SampleOps::volumeRamp(history_.work(), view_.sel, startPct, endPct, normalize,
                                   med::Config::getValue(1904));
    });
}

// 0x498F00: the whole sample resampled; the loop scaled and switched off
// (Song::setSampleLoop(.., false) on the current sample before the commit,
// as MED).
void SampleEdWin::ChangeRate(int newRate, int oldRate)
{
    if (!cur_ || !newRate || !oldRate)
        return;
    BeginOperation();
    SetStatusText(str(444).c_str());
    med::SampleLoop loop;
    if (!med::SampleOps::changeRate(history_.work(), *cur_, newRate, oldRate, med::Config::getValue(1948) == 0,
                                    loop)) {
        SetStatusText("");
        history_.abortOperation();
        return;
    }
    if (med::Song* s = song()) {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->setSampleLoop(unsigned(instrIdx_), loop.start, loop.length, false);
    }
    SetStatusText("");
    EndOperation();
}

// 0x4990D0
void SampleEdWin::MixClipboard(int clipVolPct, int origVolPct)
{
    if (!cur_ || !med::app().sampleClipboard.length())
        return;
    rangeOp(*this, 447, [&] {
        med::SampleOps::mixClipboard(history_.work(), view_.sel, med::app().sampleClipboard, clipVolPct, origVolPct);
    });
}

// 0x4994F0 (string 406; MED's progress window with Abort is not here: the
// filter runs synchronously)
void SampleEdWin::FirFilter(int type, int freq1, int freq2, int gain)
{
    if (!cur_)
        return;
    rangeOp(*this, 406, [&] {
        med::SampleOps::firFilter(history_.work(), view_.sel, med::SampleFilterType(type), freq1, freq2, gain,
                                  uint32_t(playFreq(instr_)), {});
    });
}

// 0x499BD0 (string 452); every result records an undo step.
med::TimeStretchResult SampleEdWin::TimeStretch(float percent, unsigned grainSize)
{
    med::TimeStretchResult r = med::TimeStretchResult::Ok;
    rangeOp(*this, 452, [&] { r = med::SampleOps::timeStretch(history_.work(), *cur_, percent, grainSize); });
    return r;
}

// 0x49A140: QueryPerformanceCounter's low part as the noise's entropy.
void SampleEdWin::AddNoise(int amount)
{
    if (!cur_)
        return;
    rangeOp(*this, 448, [&] {
        med::SampleOps::addNoise(history_.work(), view_.sel, amount,
                                 [] { return uint32_t(SDL_GetPerformanceCounter()); });
    });
}

// 0x49A330 (Config 1920: cross echo)
void SampleEdWin::Echo(int delayMs, int feedbackPct)
{
    rangeOp(*this, 449, [&] {
        med::SampleOps::echo(history_.work(), view_.sel, delayMs, feedbackPct, uint32_t(playFreq(instr_)),
                             med::Config::isEnabled(1920));
    });
}

// 0x49A630
void SampleEdWin::SetLength(int newLen, unsigned mode)
{
    med::Song* s = song();
    if (!s)
        return;
    if (cur_ && newLen == cur_->length() && mode)
        return;
    if (newLen < 2) {
        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
        s->removeInstrumentSample(instrIdx_);
        return;
    }
    auto run = [newLen](unsigned m) {
        SampleEdWin* w = GetInstance();
        if (!w)
            return;
        if (m == 0) {
            med::Song* sg = song();
            if (med::Instrument* ins = sg ? sg->instrument(unsigned(sg->curInstrument)) : nullptr)
                ins->setVolume(127);
        }
        med::SampleOps::setLength(w->History().work(), newLen, med::SetLengthMode(m));
        w->EndOperation();
    };
    BeginOperation();
    if (mode == 3) {
        // string 408: Yes keeps the frames (1), No resets the instrument without its volume (0)
        ui::MessageBox(str(408), str(284), ui::MB_YESNOCANCEL, [newLen](int r) {
            SampleEdWin* w = GetInstance();
            if (!w)
                return;
            if (r == ui::IDCANCEL) {
                w->EndOperation();
                return;
            }
            med::SampleOps::setLength(w->History().work(), newLen,
                                      r == ui::IDYES ? med::SetLengthMode::AtEnd : med::SetLengthMode::ResetInstrument);
            w->EndOperation();
        });
        return;
    }
    run(mode);
}

// 0x49A860: the player's period row for finetune 0 (Player+9404 =
// noteFreq[8]); string 446.
void SampleEdWin::CreateChord(uint8_t base, uint8_t n1, uint8_t n2, uint8_t n3, bool shortest, bool normalize)
{
    if (!cur_ || !base || !player())
        return;
    BeginOperation();
    SetStatusText(str(446).c_str());
    const auto& row = player()->noteFreq[8];
    const bool done = med::SampleOps::createChord(history_.work(), *cur_, std::span<const uint16_t>(row.data(), row.size()),
                                                  base, n1, n2, n3, shortest, normalize);
    SetStatusText("");
    if (!done) {
        history_.abortOperation();
        return;
    }
    EndOperation();
}

// 0x49AAF0: see SampleRecorder.
void SampleEdWin::RecordSample(int device, int rate)
{
    if (!cur_)
        return;
    BeginOperation();
    StopPlay();
    g_recorder = std::make_unique<SampleRecorder>(history_.work(), device, rate, [rate] {
        // the wait loop's end: waveInReset / Close, the instrument's rate, the redraw
        SampleEdWin* w = GetInstance();
        if (w) {
            if (w->Instr()) {
                std::lock_guard<std::recursive_mutex> lock(med::app().songLock);
                w->Instr()->setDefaultFreq(rate);
            }
            w->View().DrawWaveform();
            w->EndOperation();
        }
        // destroyed from the event loop, after this callback returns
        slint::invoke_from_event_loop([] { g_recorder.reset(); });
    });
    if (!g_recorder->Start()) {
        g_recorder.reset();
        history_.abortOperation();
    }
}

// 0x49AF70 (strings 450 compress / 451 expand)
void SampleEdWin::CompressExpand(int amount)
{
    if (!cur_ || !amount)
        return;
    rangeOp(*this, amount > 0 ? 450 : 451,
            [&] { med::SampleOps::compressExpand(history_.work(), view_.sel, amount); });
}

// 0x49BC80
void SampleEdWin::RemoveDC()
{
    AdjustDC(GetRangeDcOffset() << 8);
}

// ---- the panel ----------------------------------------------------------------

void SampleEdWin::setStatus(int part, const std::string& text)
{
    const slint::SharedString t(text);
    switch (part) {
    case 0: Ui().set_status0(t); break;
    case 1: Ui().set_status1(t); break;
    case 2: Ui().set_status2(t); break;
    default: Ui().set_status3(t); break;
    }
}

void SampleEdWin::setRangeEdits(bool start, bool end)
{
    if (start)
        Ui().set_start_text(slint::SharedString(std::to_string(unsigned(view_.sel.start))));
    if (end)
        Ui().set_end_text(slint::SharedString(std::to_string(unsigned(view_.sel.end))));
}

void SampleEdWin::enableFields(bool length, bool range, bool rate)
{
    Ui().set_length_enabled(length);
    Ui().set_range_enabled(range);
    Ui().set_rate_enabled(rate);
}

void SampleEdWin::setLengthText(int v)
{
    Ui().set_length_text(slint::SharedString(std::to_string(unsigned(v))));
}

// NoteAndFreq 108's 0x502: the frequency and its note (Mixer::freqToNote,
// MED's note names).
void SampleEdWin::setRateText(int hz)
{
    Ui().set_rate_text(slint::SharedString(std::to_string(hz)));
    static const char* const names[12] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};
    std::string note;
    if (hz > 0) {
        const int n = med::Mixer::freqToNote(unsigned(hz), nullptr);
        if (n > 0)
            note = std::string(names[(n - 1) % 12]) + std::to_string((n - 1) / 12 + 1);
    }
    Ui().set_rate_note(slint::SharedString(note));
}

void SampleEdWin::SetScrollBars(int hMax, int hPage, int hPos, bool hEnabled, int vMax, int vPos, bool vEnabled)
{
    Ui().set_h_maximum(hMax);
    Ui().set_h_page(hPage);
    Ui().set_h_value(hPos);
    Ui().set_h_enabled(hEnabled);
    Ui().set_v_maximum(vMax);
    Ui().set_v_value(vPos);
    Ui().set_v_enabled(vEnabled);
}

void SampleEdWin::refreshCommands()
{
    commands::RefreshStates();
}

// ---- start-up -------------------------------------------------------------------

namespace {

// MENU 127's items and the toolbar's buttons (bitmap 108).
constexpr int kCommands[] = {
    113, 114,
    40116, 40117, 40118, 40119, 40120, 40121, 40122, 40123, 40125, 40126, 40127, 40128, 40129, 40130,
    40131, 40132, 40133, 40134, 40135, 40136, 40137, 40138, 40139, 40140, 40141, 40142, 40143, 40144,
    40145, 40146, 40147, 40148, 40149, 40150, 40151, 40152, 40153, 40154, 40155, 40156, 40157, 40158,
    40159, 40160, 40161, 40162, 40163, 40164, 40165, 40166, 40167, 40168, 40170, 40171, 40174, 40175,
    40176, 40177, 40178, 40179, 40180, 40181, 40182, 40183, 40184, 40241, 40248, 40250, 40281, 40282,
};

// 0x448450 cmd_openSampleEditor: a window already open came to the front
// (MWindow::createWindow's OM_Error_Cancel); a new one was created and
// sent 0x500 with the song's current instrument.
void cmdOpenSampleEditor()
{
    if (panels::Shown(panels::Id::SampleEditor))
        return;
    panels::Show(panels::Id::SampleEditor, true);
}

void opened(bool shown)
{
    if (shown) {
        if (!g_window) {
            g_window = std::make_unique<SampleEdWin>();
            g_window->Create();
            med::Song* s = song();
            g_window->WndProc(SEW_SELECT_INSTRUMENT, 0, s ? s->curInstrument : 0);
        }
    } else {
        g_window.reset();
    }
    commands::RefreshStates();
}

} // namespace

MED_UI_STARTUP(60)
{
    // the tuning tone (g_sampleCopyBuffer): MED's 8-frame sine
    if (!med::app().sampleCopyBuffer.length())
        med::app().sampleCopyBuffer = *med::createSineWaveSample();

    commands::Register(40043, {cmdOpenSampleEditor, nullptr, [] { return panels::Shown(panels::Id::SampleEditor); }});
    panels::OnShown(panels::Id::SampleEditor, opened);

    for (int id : kCommands) {
        commands::Handler h(
            [id] {
                if (SampleEdWin* w = SampleEdWin::GetInstance())
                    w->OnCommand(id);
            },
            [id] {
                SampleEdWin* w = SampleEdWin::GetInstance();
                return w && w->CommandEnabled(id);
            });
        if (id == 40168)
            h.checked = [] { return g_sedZoomRangeMode; };
        commands::Register(id, std::move(h));
    }

    const SampleEdUi& g = Ui();
    g.on_menu([](int index, float x, float y) {
        if (SampleEdWin* w = SampleEdWin::GetInstance())
            w->Sync();
        ui::PopupMenu(generated::MenuId::SampleEditor, index, x, y);
    });
    g.on_edit_committed([](int id, slint::SharedString text) {
        (void)text;
        if (SampleEdWin* w = SampleEdWin::GetInstance())
            w->WndProc(SEW_EDIT_COMMIT, uintptr_t(id), 0);
    });
    g.on_hscroll([](int code, int pos) {
        if (SampleEdWin* w = SampleEdWin::GetInstance()) {
            w->Sync();
            w->View().OnHScroll(code, pos);
        }
    });
    g.on_vscroll([](int code, int pos) {
        if (SampleEdWin* w = SampleEdWin::GetInstance()) {
            w->Sync();
            w->View().OnVScroll(code, pos);
        }
    });

    // libmed's messages to the sample editor (Song+10376)
    ui::OnInstrMsg(med::InstrWindow::SampleEditor, [](med::InstrMsg msg, uintptr_t wParam, intptr_t lParam) {
        if (SampleEdWin* w = SampleEdWin::GetInstance())
            w->WndProc(uint32_t(msg), wParam, lParam);
    });
    ui::OnMainMsg(med::MainMsg::SongChanged, [](uintptr_t, intptr_t) {
        if (SampleEdWin* w = SampleEdWin::GetInstance())
            w->Sync();
    });
}

} // namespace sampleed
