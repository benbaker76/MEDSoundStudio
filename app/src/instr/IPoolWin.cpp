#include "instr/IPoolWin.h"

#include "App.h"
#include "Commands.h"
#include "instr/InstrCommands.h"
#include "FileDialogs.h"
#include "dialogs/MessageBox.h"
#include "instr/IPoolInstrPropDlg.h"
#include "instr/InstrCommon.h"
#include "panels/Panels.h"
#include "ui/HostEvents.h"
#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Errors.h>
#include <med/Host.h>
#include <med/InstrPool.h>
#include <med/Sample.h>
#include <med/Song.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <memory>
#include <system_error>

namespace instr {

namespace fs = std::filesystem;

namespace {

constexpr int kWindowId = 4;   // WindowList id of the pool window

IPoolWin* g_window = nullptr;

const InstrPoolUi& Ui() { return (*TheApp().ui)->global<InstrPoolUi>(); }

med::InstrPool* Pool() { return med::app().instrPool.get(); }

int DirCount()
{
    med::InstrPool* p = Pool();
    return p ? int(p->dirs.size()) : 0;
}

void Report(const med::OM_Error& e)
{
    if (e.showsMessage())
        ui::MessageBox(e.message(), med::loadStr(e.captionId()), ui::MB_OK | ui::MB_ICONEXCLAMATION);
}

// MED's lstrcmpi on an extension
bool EndsWithNoCase(const std::string& s, size_t at, const char* ext)
{
    return SDL_strcasecmp(s.c_str() + at, ext) == 0;
}

// FolderReq::browse (0x461C50, ui.framework): SHBrowseForFolder. SDL's
// folder dialog; the answer on the UI thread.
void BrowseFolder(std::function<void(const std::string&)> done)
{
    auto* fn = new std::function<void(const std::string&)>(std::move(done));
    SDL_ShowOpenFolderDialog(
        [](void* user, const char* const* list, int) {
            std::unique_ptr<std::function<void(const std::string&)>> f(
                static_cast<std::function<void(const std::string&)>*>(user));
            if (!list || !list[0])
                return;
            std::string path = list[0];
            auto cb = std::move(*f);
            slint::invoke_from_event_loop([cb, path] { cb(path); });
        },
        fn, TheApp().window, nullptr, false);
}

// PlaySoundA(file, 0, SND_ASYNC | SND_FILENAME): a WAV file on the default
// device; a new sound stops the one playing.
SDL_AudioStream* g_sound = nullptr;

void PlaySoundFile(const std::string& path)
{
    if (g_sound) {
        SDL_DestroyAudioStream(g_sound);
        g_sound = nullptr;
    }
    SDL_AudioSpec spec;
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (!SDL_LoadWAV(path.c_str(), &spec, &buf, &len))
        return;
    g_sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (g_sound) {
        SDL_PutAudioStreamData(g_sound, buf, int(len));
        SDL_FlushAudioStream(g_sound);
        SDL_ResumeAudioStreamDevice(g_sound);
    }
    SDL_free(buf);
}

// The column widths: MED gave each detail column its title's width + 16
// and the name column the rest of the window (at least 100 px here).
std::vector<float> ColumnWidths(const std::vector<std::string>& titles)
{
    std::vector<float> w;
    for (const std::string& t : titles)
        w.push_back(7.0f * float(t.size()) + 16.0f);
    w[0] = 140.0f;
    return w;
}

std::vector<std::string> ColumnTitles()
{
    return {med::loadStr(504), med::loadStr(505), med::loadStr(506), med::loadStr(507),
            med::loadStr(508), med::loadStr(509), med::loadStr(510)};
}

} // namespace

IPoolWin* IPoolWin::Instance()
{
    return g_window;
}

// 0x468050
IPoolWin::IPoolWin() = default;

// 0x468080
IPoolWin::~IPoolWin()
{
    if (g_window == this)
        g_window = nullptr;
}

med::IPoolDir* IPoolWin::currentDir()
{
    med::InstrPool* p = Pool();
    if (!p || curDir_ < 0 || size_t(curDir_) >= p->dirs.size())
        return nullptr;
    return &p->dirs[size_t(curDir_)];
}

// ---- the list view ---------------------------------------------------------

void IPoolWin::lvDeleteAllItems()
{
    rows_.clear();
    focus_ = anchor_ = editing_ = -1;
}

void IPoolWin::lvInsertItem(int index, const std::string& name)
{
    Row r;
    r.cells.assign(7, std::string());
    r.cells[0] = name;
    index = std::clamp(index, 0, int(rows_.size()));
    rows_.insert(rows_.begin() + index, std::move(r));
}

void IPoolWin::lvSetItemText(int index, int column, const std::string& text)
{
    if (index >= 0 && size_t(index) < rows_.size() && column >= 0 && column < 7)
        rows_[size_t(index)].cells[size_t(column)] = text;
}

void IPoolWin::lvDeleteItem(int index)
{
    if (index >= 0 && size_t(index) < rows_.size())
        rows_.erase(rows_.begin() + index);
}

int IPoolWin::lvSelectedCount() const
{
    return int(std::count_if(rows_.begin(), rows_.end(), [](const Row& r) { return r.selected; }));
}

bool IPoolWin::lvSelected(int index) const
{
    return index >= 0 && size_t(index) < rows_.size() && rows_[size_t(index)].selected;
}

void IPoolWin::lvSelectOnly(int index)
{
    for (size_t i = 0; i < rows_.size(); i++)
        rows_[i].selected = int(i) == index;
    focus_ = anchor_ = index;
}

void IPoolWin::pushRows()
{
    auto model = std::make_shared<slint::VectorModel<PoolRow>>();
    for (const Row& r : rows_) {
        PoolRow pr;
        pr.cells = std::make_shared<slint::VectorModel<slint::SharedString>>(
            std::vector<slint::SharedString>(r.cells.begin(), r.cells.end()));
        pr.selected = r.selected;
        model->push_back(pr);
    }
    model_ = model;
    Ui().set_rows(model);
    Ui().set_focus_row(focus_);
    Ui().set_editing(editing_);
    TheApp().dirty = true;
}

void IPoolWin::pushRow(int index)
{
    if (!redraw_)
        return;
    if (index < 0 || size_t(index) >= rows_.size() || !model_ || model_->row_count() != rows_.size()) {
        pushRows();
        return;
    }
    const Row& r = rows_[size_t(index)];
    PoolRow pr;
    pr.cells = std::make_shared<slint::VectorModel<slint::SharedString>>(
        std::vector<slint::SharedString>(r.cells.begin(), r.cells.end()));
    pr.selected = r.selected;
    model_->set_row_data(size_t(index), pr);
    TheApp().dirty = true;
}

void IPoolWin::pushView()
{
    const std::vector<std::string> titles = ColumnTitles();
    const std::vector<float> widths = ColumnWidths(titles);
    float total = 0;
    for (float x : widths)
        total += x;
    Ui().set_details(med::Config::getValue(2350) != 0);
    Ui().set_column_titles(std::make_shared<slint::VectorModel<slint::SharedString>>(
        std::vector<slint::SharedString>(titles.begin(), titles.end())));
    Ui().set_column_widths(std::make_shared<slint::VectorModel<float>>(widths));
    Ui().set_list_width(total);
    TheApp().dirty = true;
}

// ---- MED's functions --------------------------------------------------------

// 0x469D10
void IPoolWin::Create()
{
    g_window = this;
    Ui().set_title(slint::SharedString(med::loadStr(475)));
    Ui().set_folder_label(slint::SharedString(med::loadStr(476)));
    std::vector<slint::SharedString> menus;
    for (const generated::MenuNode& n : generated::Menu(generated::MenuId::InstrumentPool)) {
        std::string t;
        for (const char* c = n.text ? n.text : ""; *c; c++)
            if (*c != '&')
                t += *c;
        menus.emplace_back(t);
    }
    Ui().set_menus(std::make_shared<slint::VectorModel<slint::SharedString>>(menus));
    // the list view's style from config 2350, the columns
    pushView();
    // Config::apply(2350 .. 2353): their callbacks set the menus' marks
    for (int id = 2350; id <= 2353; id++)
        med::Config::apply(id);
    FillDirCombo();
}

// 0x4683F0
void IPoolWin::OnLoadInstrument()
{
    // FileReq::setFileNameSanitized(g_fileDialog, "Instruments"), title 514
    files::Save({{med::loadStr(514), "txt"}, {med::loadStr(503), "*"}}, "Instruments", [](const std::string& path) {
        med::InstrPool* p = Pool();
        if (!p)
            return;
        try {
            p->saveIndex(path);
        } catch (const med::OM_Error& e) {
            Report(e);
        }
    });
}

// 0x468470
void IPoolWin::CallVfunc104()
{
    panels::Show(panels::Id::InstrumentPool, false);
}

// 0x468490
void IPoolWin::SetViewIcon()
{
    med::Config::set(2350, 1, false);
    pushView();
}

// 0x4684E0
void IPoolWin::SetViewReport()
{
    med::Config::set(2350, 0, false);
    pushView();
}

// 0x468520
void IPoolWin::OnChooseDir()
{
    SetStatus(med::loadStr(502));
    BrowseFolder([](const std::string& path) {
        med::InstrPool* p = Pool();
        if (!p)
            return;
        try {
            p->addDirectory(path);
        } catch (const med::OM_Error& e) {
            Report(e);
        }
    });
}

// 0x468560
void IPoolWin::SetSortMode0() { med::Config::set(2351, 0, false); }
// 0x468580
void IPoolWin::SetSortMode1() { med::Config::set(2351, 1, false); }
// 0x4685A0
void IPoolWin::SetSortMode2() { med::Config::set(2351, 2, false); }
// 0x4685C0
void IPoolWin::SetSortMode3() { med::Config::set(2351, 3, false); }
// 0x4685E0
void IPoolWin::SetSortMode4() { med::Config::set(2351, 4, false); }
// 0x468600
void IPoolWin::SetFilter0() { med::Config::set(2352, 0, false); }
// 0x468620
void IPoolWin::SetFilter1() { med::Config::set(2352, 1, false); }
// 0x468640
void IPoolWin::SetFilter2() { med::Config::set(2352, 2, false); }
// 0x468660
void IPoolWin::SetFilter3() { med::Config::set(2352, 3, false); }

// 0x468BE0
void IPoolWin::UpdateStatusText()
{
    std::string text;
    med::InstrPool* p = Pool();
    if (curDir_ >= 0 && p && size_t(curDir_) < p->dirs.size()) {
        long total = 0;
        for (const med::IPoolDir& d : p->dirs)
            total += long(d.entries.size());
        text = Format(med::loadStr(522).c_str(), long(curDir_ + 1), long(p->dirs.size()),
                      long(p->dirs[size_t(curDir_)].entries.size()), total);
    }
    Ui().set_status(slint::SharedString(text));
}

// 0x468D70
void IPoolWin::UpdateSelection()
{
    entry_ = nullptr;
    if (lvSelectedCount() == 1 && curDir_ >= 0) {
        if (med::IPoolDir* d = currentDir()) {
            for (size_t i = 0; i < d->entries.size(); i++) {
                if (lvSelected(int(i))) {
                    entry_ = d->entryAt(int(i));
                    break;
                }
            }
        }
    }
    IPoolInstrPropDlg::RefreshFields();
}

// 0x468E60
void IPoolWin::OnClearPool()
{
    if (!DirCount())
        return;
    ui::MessageBox(med::loadStr(519), med::loadStr(284), ui::MB_YESNO | ui::MB_ICONQUESTION, [](int r) {
        if (r != ui::IDYES || !Pool())
            return;
        Pool()->dirs.clear();
        // WindowList::sendToId(4, 0x8103)
        if (IPoolWin* w = Instance())
            w->OnUserMessage(0x8103, 0, 0);
    });
}

// 0x468EF0
void IPoolWin::OnAddDirectory()
{
    // g_fileDialog's 0xDC6B6B flag cleared; title string 513
    files::Open({{med::loadStr(513), "txt"}, {med::loadStr(503), "*"}}, [](const std::string& path) {
        auto load = [path](bool merge) {
            med::InstrPool* p = Pool();
            if (!p)
                return;
            try {
                p->loadIndex(path, merge);
            } catch (const med::OM_Error& e) {
                Report(e);
            }
        };
        if (!DirCount()) {
            load(true);
            return;
        }
        ui::MessageBox(med::loadStr(517), med::loadStr(284), ui::MB_YESNOCANCEL | ui::MB_ICONQUESTION,
                       [load](int r) {
                           if (r == ui::IDYES)
                               load(false);
                           else if (r == ui::IDNO)
                               load(true);
                       });
    });
}

// 0x469120
void IPoolWin::OnInstrProperties()
{
    if (ui::OpenDialog(148))
        return;   // MDialog::show: the open one is brought to the top
    ui::Dialog::Show(std::make_unique<IPoolInstrPropDlg>());
}

// 0x469470
void IPoolWin::InsertItem(med::IPoolEntry* e, int index)
{
    lvInsertItem(index, e ? e->name : std::string());
    UpdateItem(e, index, 0xFFFFFFFF);
}

// loc_4680F0 (nanomite-protected; the columns from its readable parts):
// loop start / length, transpose and finetune shown when not 0 ("%ld"),
// the loop as string 511 "->" or 512 "<->" when on, the volume always.
void IPoolWin::UpdateItem(med::IPoolEntry* e, int index, unsigned mask)
{
    if (!e)
        return;
    auto num = [](long v) { return v ? Format("%ld", v) : std::string(); };
    if (mask & 1)
        lvSetItemText(index, 1, num(e->loopStart));
    if (mask & 2)
        lvSetItemText(index, 2, num(e->loopLength));
    if (mask & 0x20) {
        std::string loop;
        if (e->flags & med::IPoolEntry::FlagLoop)
            loop = med::loadStr((e->flags & med::IPoolEntry::FlagPingPong) ? 512 : 511);
        lvSetItemText(index, 3, loop);
    }
    if (mask & 4)
        lvSetItemText(index, 4, num(e->transpose));
    if (mask & 8)
        lvSetItemText(index, 5, num(e->fineTune));
    if (mask & 0x10)
        lvSetItemText(index, 6, Format("%ld", long(e->volume)));
    pushRow(index);
}

// 0x4694E0
void IPoolWin::FillList()
{
    lvDeleteAllItems();
    if (curDir_ >= 0) {
        if (med::IPoolDir* d = currentDir()) {
            redraw_ = false;   // WM_SETREDRAW
            for (size_t i = 0; i < d->entries.size(); i++)
                InsertItem(d->entryAt(int(i)), int(i));
            redraw_ = true;
        }
    }
    pushRows();
}

// 0x469600
void IPoolWin::SelectDir(int dirIdx)
{
    const int count = DirCount();
    if (dirIdx >= count)
        dirIdx = count - 1;
    curDir_ = dirIdx;
    Ui().set_current_dir(dirIdx);
    FillList();
    UpdateSelection();
    UpdateStatusText();
}

// 0x469660
void IPoolWin::RemoveSelectedEntries()
{
    if (curDir_ < 0 || !lvSelectedCount())
        return;
    med::IPoolDir* d = currentDir();
    if (!d)
        return;
    for (size_t i = 0; i < d->entries.size(); i++)
        if (lvSelected(int(i)))
            d->entryAt(int(i))->flags |= med::IPoolEntry::FlagDeleted;
    d->purgeDeleted();
    SelectDir(curDir_);
}

// 0x469BB0
void IPoolWin::FillDirCombo()
{
    std::vector<slint::SharedString> names;
    if (med::InstrPool* p = Pool())
        for (const med::IPoolDir& d : p->dirs)
            names.emplace_back(d.name());
    Ui().set_dirs(std::make_shared<slint::VectorModel<slint::SharedString>>(names));
    const int count = int(names.size());
    if (curDir_ < 0 && count > 0)
        curDir_ = 0;
    int cur = curDir_;
    if (cur >= count)
        cur = count - 1;
    curDir_ = cur;
    Ui().set_current_dir(cur);
    FillList();
    UpdateSelection();
    UpdateStatusText();
}

// 0x46A0C0: the purge and the refill happen whatever the answer.
void IPoolWin::DeleteSelectedFiles()
{
    if (curDir_ < 0)
        return;
    int count = lvSelectedCount();
    if (count <= 0 || !currentDir())
        return;
    ui::MessageBox(med::loadStr(520), med::loadStr(284), ui::MB_YESNO | ui::MB_ICONQUESTION, [count](int r) mutable {
        IPoolWin* w = Instance();
        med::IPoolDir* d = w ? w->currentDir() : nullptr;
        if (!d)
            return;
        if (r == ui::IDYES) {
            for (size_t i = 0; i < d->entries.size(); i++) {
                if (!w->lvSelected(int(i)))
                    continue;
                --count;
                med::IPoolEntry* e = d->entryAt(int(i));
                std::error_code ec;
                fs::remove(med::IPoolEntryRef{e->dir, e->name}.fullPath(), ec);   // DeleteFileA
                e->flags |= med::IPoolEntry::FlagDeleted;
                if (!count)
                    break;
            }
        }
        d->purgeDeleted();
        w->SelectDir(w->curDir_);
    });
}

// 0x46A230
void IPoolWin::AddNewEntry()
{
    if (curDir_ < 0)
        return;
    med::IPoolDir* d = currentDir();
    if (!d)
        return;
    const int idx = d->insertEntrySorted(med::IPoolEntry(med::loadStr(521)));
    SelectDir(curDir_);
    // SetFocus(list), LVM_EDITLABEL
    editing_ = idx;
    pushRows();
}

// 0x46A340
void IPoolWin::PlaySelected()
{
    if (curDir_ < 0 || !lvSelectedCount())
        return;
    med::IPoolDir* d = currentDir();
    if (!d)
        return;
    for (size_t i = 0; i < d->entries.size(); i++) {
        if (lvSelected(int(i))) {
            med::IPoolEntry* e = d->entryAt(int(i));
            PlaySoundFile(med::IPoolEntryRef{e->dir, e->name}.fullPath());
        }
    }
}

// 0x46A450: FindFirstFile(dir\*.*) without hidden, system and directory
// entries (attributes & 0x16).
void IPoolWin::RescanDir()
{
    if (curDir_ < 0)
        return;
    if (med::IPoolDir* d = currentDir()) {
        for (med::IPoolEntry& e : d->entries)
            e.flags |= med::IPoolEntry::FlagDeleted;
        std::error_code ec;
        for (fs::directory_iterator it(d->path, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code ec2;
            if (it->is_directory(ec2))
                continue;
            const std::string name = it->path().filename().string();
            if (name.empty() || name[0] == '.')
                continue;   // hidden
            if (med::IPoolEntry* e = d->findEntryByName(name))
                e->flags &= uint8_t(~med::IPoolEntry::FlagDeleted);
            else
                d->insertEntrySorted(med::IPoolEntry(name));
        }
        d->purgeDeleted();
    }
    SelectDir(curDir_);
}

// 0x46A930. MED joined the folder and the instrument's name without a
// separator (IPoolDir::name has no trailing backslash), so the file went
// beside the folder as "<folder><name>", while the entry (named after the
// instrument, without the extension) went into the folder. Kept.
void IPoolWin::StoreInstruments(unsigned first, unsigned count)
{
    if (curDir_ < 0)
        return;
    med::IPoolDir* d = currentDir();
    med::Song* song = CurSong();
    if (!d || !song)
        return;
    for (unsigned i = first; i < first + count; i++) {
        med::Instrument* in = song->instrument(i);
        med::Sample* smp = i < unsigned(med::MaxInstruments) ? song->sample(int(i)) : nullptr;
        if (!in || !smp || in->name.empty())
            continue;
        int format = 0;   // MED left it unset for synth sounds (saveSynthInstrFile ignores it)
        if (in->type != med::InstrumentType::Synth) {
            if (smp->is16Bit) {
                static const int k16[] = {0, 1, 2, 5};
                format = k16[std::clamp(med::Config::getValue(2352), 0, 3)];
            } else {
                static const int k8[] = {0, 1, 2, 3, 5};
                format = k8[std::clamp(med::Config::getValue(2351), 0, 4)];
            }
        }
        std::string path = d->name() + in->name;
        if (med::Config::getValue(2353)) {
            size_t end = path.size();
            if (end > 4) {
                if (EndsWithNoCase(path, end - 4, ".wav") || EndsWithNoCase(path, end - 4, ".iff") ||
                    EndsWithNoCase(path, end - 4, ".aif"))
                    end -= 4;
                else if (end > 5 && EndsWithNoCase(path, end - 5, ".maud"))
                    end -= 5;
            }
            path.resize(end);
            switch (format) {
            case 0: path += ".wav"; break;
            case 1: path += ".aif"; break;
            case 2: path += ".maud"; break;
            case 3: path += ".iff"; break;
            default: break;
            }
        }
        try {
            if (in->type == med::InstrumentType::Synth)
                song->saveSynthInstrFile(i, path);
            else
                song->saveSample(i, path, format);
        } catch (const med::OM_Error& e) {
            Report(e);
        }
        med::IPoolEntry e;
        e.name = in->name;
        if (smp->data) {
            e.loopStart = smp->data->loopStart;
            e.loopLength = smp->data->loopEnd - smp->data->loopStart;
            if (e.loopLength < 4)
                e.loopLength = 0;
        }
        e.volume = uint8_t(in->volume);
        e.transpose = int8_t(in->transpose);
        e.fineTune = int8_t(in->fineTune);
        if (smp->data && smp->data->loop)
            e.flags |= med::IPoolEntry::FlagLoop;
        if (smp->data && smp->data->pingPong)
            e.flags |= med::IPoolEntry::FlagPingPong;
        d->insertEntrySorted(e);
    }
    SelectDir(curDir_);
}

// 0x46AD20
void IPoolWin::StoreCurrentInstrument()
{
    if (med::Song* s = CurSong())
        StoreInstruments(unsigned(s->curInstrument), 1);
}

// 0x46AD40
void IPoolWin::StoreAllInstruments()
{
    StoreInstruments(0, 63);
}

// 0x46AD60
void IPoolWin::RemoveDir()
{
    if (curDir_ < 0 || !currentDir())
        return;
    med::IPoolDir* d = currentDir();
    if (d->entries.empty()) {
        Pool()->removeDir(curDir_);
        OnUserMessage(0x8103, 0, 0);
        return;
    }
    ui::MessageBox(med::loadStr(518), med::loadStr(284), ui::MB_YESNOCANCEL | ui::MB_ICONQUESTION, [](int r) {
        IPoolWin* w = Instance();
        if (!w || r == ui::IDCANCEL)
            return;
        med::IPoolDir* d = w->currentDir();
        if (r == ui::IDYES && d) {
            // every file but "." names, then the folder (RemoveDirectoryA)
            std::error_code ec;
            for (fs::directory_iterator it(d->path, ec), end; !ec && it != end; it.increment(ec)) {
                const std::string name = it->path().filename().string();
                if (!name.empty() && name[0] != '.') {
                    std::error_code ec2;
                    fs::remove(d->makeFilePath(name), ec2);
                }
            }
            std::error_code ec3;
            fs::remove(d->path, ec3);
        }
        if ((r == ui::IDYES || r == ui::IDNO) && d)
            Pool()->removeDir(w->curDir_);
        w->OnUserMessage(0x8103, 0, 0);
    });
}

// 0x46B000
int IPoolWin::OnCommand(int id, int code)
{
    if (code) {
        // CBN_SELCHANGE of the folder combo box
        if (code == 1 && id == 0x6F)
            SelectDir(Ui().get_current_dir());
        return 0;
    }
    switch (id) {
    case 0x9D0D: StoreCurrentInstrument(); break;
    case 0x9D0E: case 0x9D1C: DeleteSelectedFiles(); break;
    case 0x9D0F: case 0x9D1F: OnInstrProperties(); break;
    case 0x9D10: case 0x9D16: OnChooseDir(); break;
    case 0x9D11: case 0x9D17: RemoveDir(); break;
    case 0x9D12: OnClearPool(); break;
    case 0x9D13: case 0x6D: OnAddDirectory(); break;
    case 0x9D14: case 0x6E: OnLoadInstrument(); break;
    case 0x9D15: CallVfunc104(); break;
    case 0x9D18: RescanDir(); break;
    case 0x9D1A: case 0x9D29: LoadSelected(); break;
    case 0x9D1B: StoreCurrentInstrument(); break;
    case 0x9D1D: AddNewEntry(); break;
    case 0x9D1E: RemoveSelectedEntries(); break;
    case 0x9D20: SetSortMode0(); break;
    case 0x9D21: SetSortMode1(); break;
    case 0x9D22: SetSortMode2(); break;
    case 0x9D23: SetSortMode3(); break;
    case 0x9D24: SetSortMode4(); break;
    case 0x9D25: SetFilter0(); break;
    case 0x9D26: SetFilter1(); break;
    case 0x9D27: SetFilter2(); break;
    case 0x9D28: SetFilter3(); break;
    case 0x9D2A: StoreAllInstruments(); break;
    case 0x9D2B: SetViewReport(); break;
    case 0x9D2C: SetViewIcon(); break;
    case 0x9D2D: med::Config::toggle(2353); break;
    case 0x9D60: PlaySelected(); break;
    default: break;
    }
    return 0;
}

// 0x46B670
int IPoolWin::OnUserMessage(uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    switch (msg) {
    case 0x8100:
    case 0x8103:
        FillDirCombo();
        break;
    case 0x8102:
        SelectDir(int(lParam));
        break;
    case 0x8104:
        if (curDir_ >= 0) {
            if (med::IPoolDir* d = currentDir()) {
                auto* e = reinterpret_cast<med::IPoolEntry*>(wParam);
                UpdateItem(e, d->indexOf(e), unsigned(lParam));
            }
        }
        break;
    case 0x8105:
        RenameEntry(reinterpret_cast<med::IPoolEntry*>(wParam), reinterpret_cast<const char*>(lParam));
        break;
    default:
        break;
    }
    return 0;
}

// loc_468FA0 (nanomite-protected; reconstructed from its readable parts):
// the first selected entry goes into the current instrument, each further
// one into the next slot with neither a type nor a sample (string 525
// when none is left).
void IPoolWin::LoadSelected()
{
    med::Song* song = CurSong();
    if (curDir_ < 0 || !song || !lvSelectedCount())
        return;
    med::IPoolDir* d = currentDir();
    if (!d)
        return;
    int remaining = lvSelectedCount();
    int slot = song->curInstrument;
    for (size_t i = 0; i < d->entries.size() && remaining > 0; i++) {
        if (!lvSelected(int(i)))
            continue;
        if (med::IPoolEntry* e = d->entryAt(int(i))) {
            try {
                e->load(song, slot, false);
            } catch (const med::OM_Error& err) {
                Report(err);
            }
        }
        if (--remaining == 0)
            break;
        do {
            slot++;
        } while (slot < med::MaxInstruments &&
                 (song->instruments[size_t(slot)].type != med::InstrumentType::Sample || song->sample(slot)));
        if (slot >= med::MaxInstruments) {
            med::host().showStatusTimed(med::loadStr(525));
            break;
        }
    }
}

// loc_46A670 (nanomite-protected; from its readable parts): MoveFile from
// the entry's path to the new name's, IPoolDir::renameEntry, the item
// deleted and inserted at its new place, selected and made visible.
// renameEntry does not store the new name (MED's, see InstrPool.h), so the
// entry keeps its old one. Kept.
void IPoolWin::RenameEntry(med::IPoolEntry* entry, const std::string& name, int index)
{
    if (curDir_ < 0)
        return;
    med::IPoolDir* d = currentDir();
    if (!d)
        return;
    if (!entry)
        entry = d->entryAt(index);
    if (!entry)
        return;
    const int idx = d->indexOf(entry);
    if (idx < 0)
        return;
    const std::string from = med::IPoolEntryRef{d, entry->name}.fullPath();
    const std::string to = d->makeFilePath(name);
    std::error_code ec;
    fs::rename(from, to, ec);
    if (ec) {
        // OM_Error_Sys: the system's text
        ui::MessageBox(ec.message(), med::loadStr(282), ui::MB_OK | ui::MB_ICONEXCLAMATION);
        return;
    }
    const int newIdx = int(d->renameEntry(unsigned(idx), name));
    med::IPoolEntry* e = d->entryAt(newIdx);
    lvDeleteItem(idx);
    redraw_ = false;
    InsertItem(e, newIdx);
    redraw_ = true;
    lvSelectOnly(newIdx);
    editing_ = -1;
    pushRows();
    UpdateSelection();
}

// ---- the list view's notifications (0x46B420) and the panel -----------------

void IPoolWin::OnRowClicked(int row, bool control, bool shift)
{
    if (editing_ >= 0) {
        editing_ = -1;
        Ui().set_editing(-1);
    }
    // the list view's own selection rules (LVS_SHOWSELALWAYS, multiple)
    if (row < 0 || size_t(row) >= rows_.size()) {
        if (!control)
            for (Row& r : rows_)
                r.selected = false;
    } else if (control) {
        rows_[size_t(row)].selected = !rows_[size_t(row)].selected;
        focus_ = anchor_ = row;
    } else if (shift && anchor_ >= 0) {
        const int a = std::min(anchor_, row), b = std::max(anchor_, row);
        for (size_t i = 0; i < rows_.size(); i++)
            rows_[i].selected = int(i) >= a && int(i) <= b;
        focus_ = row;
    } else {
        lvSelectOnly(row);
    }
    pushRows();
    // LVN_ITEMCHANGED (state)
    UpdateSelection();
}

// NM_RCLICK: MENU 197 where the mouse is (the list view selects the item
// first when it is not selected)
void IPoolWin::OnRowRightClicked(int row, float x, float y)
{
    med::debugTrace("RCLICK: (%d,%d) state:%d change:%d\n", int(x), int(y), 0, 0);
    if (row >= 0 && !lvSelected(row)) {
        lvSelectOnly(row);
        pushRows();
        UpdateSelection();
    }
    ui::PopupMenu(generated::MenuId::PoolContext, 0, x, y);
}

// NM_DBLCLK: load, unless shift, control or alt is held
void IPoolWin::OnRowDoubleClicked(int row, bool shift, bool control, bool alt)
{
    (void)row;
    if (!shift && !control && !alt)
        LoadSelected();
}

// LVN_KEYDOWN: Enter loads, Del deletes, Esc gives the focus back to the
// main window. The arrows move the selection as the list view did.
bool IPoolWin::OnKeyDown(const std::string& key, bool control, bool shift)
{
    if (key == "\n" || key == "\r") {
        LoadSelected();
        return true;
    }
    if (key == "\x7f") {
        DeleteSelectedFiles();
        return true;
    }
    if (key == "\x1b")
        return false;   // SetFocus(main window): the panel lets the key go
    const bool up = key == "\xEF\x9C\x80", down = key == "\xEF\x9C\x81";
    if ((up || down) && !rows_.empty()) {
        int to = focus_ < 0 ? 0 : focus_ + (down ? 1 : -1);
        to = std::clamp(to, 0, int(rows_.size()) - 1);
        OnRowClicked(to, control, shift);
        return true;
    }
    if (key == "\xEF\x9C\x85" && focus_ >= 0) {   // F2: LVS_EDITLABELS
        editing_ = focus_;
        Ui().set_editing(editing_);
        return true;
    }
    return false;
}

// LVN_ENDLABELEDIT: a new text renames the entry
void IPoolWin::OnEndLabelEdit(int row, const std::string* text)
{
    editing_ = -1;
    Ui().set_editing(-1);
    if (text)
        RenameEntry(nullptr, *text, row);
}

// The menu bar (MENU 150). The popup shows one level of submenu, so the
// Settings menu's two format submenus are shown inline under their titles.
void IPoolWin::OnMenu(int index, float x, float y)
{
    const auto top = generated::Menu(generated::MenuId::InstrumentPool);
    if (index < 0 || size_t(index) >= top.size() || !top[size_t(index)].count)
        return;
    std::vector<ui::MenuItem> items = ui::MenuItems({top[size_t(index)].children, top[size_t(index)].count});
    std::vector<ui::MenuItem> flat;
    for (ui::MenuItem& m : items) {
        if (m.sub.empty()) {
            flat.push_back(std::move(m));
            continue;
        }
        if (!flat.empty() && !flat.back().separator) {
            ui::MenuItem sep;
            sep.separator = true;
            flat.push_back(sep);
        }
        ui::MenuItem title = m;
        title.sub.clear();
        title.id = 0;
        title.enabled = false;
        flat.push_back(title);
        for (ui::MenuItem& s : m.sub) {
            s.text = "    " + s.text;
            flat.push_back(std::move(s));
        }
        ui::MenuItem sep;
        sep.separator = true;
        flat.push_back(sep);
    }
    ui::PopupMenu(flat, x, y);
}

// ---- start-up: the commands of the pool window, the panel's events ---------

namespace {

std::unique_ptr<IPoolWin> g_owned;

void RegisterPoolCommands()
{
    auto open = [] { return IPoolWin::Instance() != nullptr; };
    auto cmd = [open](int id, std::function<bool()> checked = {}) {
        commands::Register(id, {[id] {
                                    if (IPoolWin* w = IPoolWin::Instance())
                                        w->OnCommand(id, 0);
                                },
                                open, std::move(checked)});
    };
    // MENU 150 / 197 and the toolbar
    for (int id : {40205, 40206, 40207, 40208, 40209, 40210, 40211, 40212, 40213, 40214, 40215, 40216, 40218,
                   40219, 40220, 40221, 40222, 40223, 40233, 40234, 40288, 0x6D, 0x6E})
        cmd(id);
    for (int n = 0; n < 5; n++)
        cmd(40224 + n, [n] { return med::Config::getValue(2351) == n; });
    for (int n = 0; n < 4; n++)
        cmd(40229 + n, [n] { return med::Config::getValue(2352) == n; });
    cmd(40235, [] { return med::Config::getValue(2350) == 0; });
    cmd(40236, [] { return med::Config::getValue(2350) != 0; });
    cmd(40237, [] { return med::Config::getValue(2353) != 0; });
}

} // namespace

// cmd_instrumentPool (0x4486B0, commands 40058 and 40106): the window, or
// the open one (MWindow::createWindow brings it to the front).
void CmdInstrumentPool()
{
    panels::Show(panels::Id::InstrumentPool, true);
}

MED_UI_STARTUP(60)
{
    // OctaMEDApp's embedded InstrPool (g_app+23812), built with the app in
    // MED (its constructor reads Instruments.txt); libmed's AppState leaves
    // it to the program
    if (!med::app().instrPool)
        med::app().instrPool = std::make_unique<med::InstrPool>();
    RegisterPoolCommands();
    commands::Register(40058, {CmdInstrumentPool, nullptr, [] { return panels::Shown(panels::Id::InstrumentPool); }});
    commands::Register(40106, {CmdInstrumentPool});

    // the panel opens and closes: the window is created and destroyed
    panels::OnShown(panels::Id::InstrumentPool, [](bool shown) {
        if (shown) {
            g_owned = std::make_unique<IPoolWin>();
            g_owned->Create();
        } else {
            g_owned.reset();
            if (ui::OpenDialog(148))
                ui::OpenDialog(148)->End(ui::IDCANCEL);
        }
        commands::RefreshStates();
    });
    // the config callbacks of 2350 .. 2353 (0x468330 / 0x468380 checked the
    // menu items)
    for (int id = 2350; id <= 2353; id++)
        med::Config::setOnChange(id, [](med::ConfigEntry*) { commands::RefreshStates(); });

    // WindowList::sendToId(4, ...) from libmed
    ui::OnWindowMsg(kWindowId, [](uint32_t msg, uintptr_t wParam, intptr_t lParam) {
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnUserMessage(msg, wParam, lParam);
    });

    const InstrPoolUi& g = Ui();
    g.on_menu([](int index, float x, float y) {
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnMenu(index, x, y);
    });
    g.on_dir_selected([](int) {
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnCommand(0x6F, 1);
    });
    g.on_row_clicked([](int row, bool control, bool shift) {
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnRowClicked(row, control, shift);
    });
    g.on_row_right_clicked([](int row, float x, float y) {
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnRowRightClicked(row, x, y);
    });
    g.on_row_double_clicked([](int row, bool shift, bool control, bool alt) {
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnRowDoubleClicked(row, shift, control, alt);
    });
    g.on_key([](slint::SharedString key, bool control, bool shift) {
        IPoolWin* w = IPoolWin::Instance();
        return w ? w->OnKeyDown(std::string(key.data(), key.size()), control, shift) : false;
    });
    g.on_label_edited([](int row, slint::SharedString text) {
        const std::string t(text.data(), text.size());
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnEndLabelEdit(row, &t);
    });
    g.on_label_cancelled([] {
        if (IPoolWin* w = IPoolWin::Instance())
            w->OnEndLabelEdit(-1, nullptr);
    });
}

} // namespace instr
