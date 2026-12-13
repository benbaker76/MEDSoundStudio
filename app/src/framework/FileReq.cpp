#include "framework/FileReq.h"

#include "App.h"

#include <med/Host.h>
#include <med/SavedPaths.h>

#include <SDL3/SDL.h>

#include <array>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>

namespace framework {

namespace {

// SDL keeps the filters' strings until the dialog answers.
struct Pending {
    std::vector<std::string> names, patterns;
    std::vector<SDL_DialogFileFilter> filters;
    std::function<void(const std::string& path, int filter)> done;
};

void SDLCALL Answered(void* user, const char* const* files, int filter)
{
    auto* p = static_cast<Pending*>(user);
    std::string path = files && files[0] ? files[0] : "";
    if (!files)
        med::debugTrace("Error in Load Requestor 0x%x\n", 0u);   // CommDlgExtendedError
    slint::invoke_from_event_loop([p, path, filter] {
        std::unique_ptr<Pending> own(p);
        own->done(path, filter);
    });
}

// "*.wav;*.aif" -> "wav;aif"; "*.*" -> "*"
std::string SdlPattern(const std::string& med)
{
    std::string out;
    size_t i = 0;
    while (i <= med.size()) {
        size_t j = med.find(';', i);
        if (j == std::string::npos)
            j = med.size();
        std::string p = med.substr(i, j - i);
        if (p.rfind("*.", 0) == 0)
            p = p.substr(2);
        if (p == "*")
            return "*";
        if (!out.empty())
            out += ';';
        out += p;
        i = j + 1;
    }
    return out;
}

std::string DirOf(const std::string& path)
{
    // _splitpath: drive + directory, with its trailing separator
    const size_t k = path.find_last_of("\\/:");
    return k == std::string::npos ? std::string() : path.substr(0, k + 1);
}

std::string NameOf(const std::string& path)
{
    const size_t k = path.find_last_of("\\/:");
    return k == std::string::npos ? path : path.substr(k + 1);
}

} // namespace

FileReq& FileReq::Get(Kind k)
{
    // the FileReq instances 0xDC5608 + n * 0x480 with initFileTypeNames' keys
    static std::array<FileReq, size_t(Kind::Count)> reqs = {
        FileReq("FR_SONG"),     FileReq("FR_SAMPLE"),   FileReq("FR_RECSAMPLE"),
        FileReq("FR_IPOOLDIR"), FileReq("FR_ILIST"),    FileReq("FR_PRGKEYS"),
        FileReq("FR_SETTINGS"), FileReq("FR_MIDIPATCHNAMES"), FileReq("FR_MIDIMSG"),
    };
    return reqs[size_t(k)];
}

// 0x460D00 (tables off_D5317C ..: {string id, pattern} pairs)
const std::vector<FileReq::FilterDesc>& FileReq::GetFilterTable(int fileType)
{
    static const std::vector<FilterDesc> kTables[18] = {
        /* 0 */ {{655, "*.med;*.mod;*.s3m;*.xm;*.it;*.mid"}, {656, "*.med"}, {660, "*.mod"}, {661, "*.s3m"},
                 {662, "*.xm"}, {663, "*.it"}, {664, "*.mid"}, {666, "*.*"}},
        /* 1 */ {{656, "*.med"}, {657, "*.med"}, {658, "*.med"}, {659, "*.med"}, {665, "*.mid"}, {697, "*.exe"}},
        /* 2 */ {{656, "*.med"}, {657, "*.med"}, {664, "*.mid"}, {697, "*.exe"}},
        /* 3 */ {{666, "*.*"}, {667, "*.wav"}, {668, "*.aif;*.snd"}, {669, "*.svx;*.iff"}, {670, "*.maud"}},
        /* 4 */ {{667, "*.wav"}, {668, "*.aif;*.snd"}, {670, "*.maud"}, {669, "*.svx;*.iff"}, {672, "*.*"}, {673, "*.*"}},
        /* 5 */ {{667, "*.wav"}, {668, "*.aif;*.snd"}, {669, "*.svx;*.iff"}, {671, "*.*"}},
        /* 6 */ {{667, "*.wav"}, {668, "*.aif;*.snd"}, {670, "*.maud"}, {669, "*.svx;*.iff"}},
        /* 7 */ {{667, "*.wav"}, {668, "*.aif;*.snd"}, {670, "*.maud"}},
        /* 8 */ {},
        /* 9 */ {{674, "*.oms"}, {666, "*.*"}},
        /* 10 */ {{674, "*.oms"}},
        /* 11 */ {{666, "*.*"}},
        /* 12 */ {{675, "*.omm"}, {666, "*.*"}},
        /* 13 */ {{675, "*.omm"}, {676, "*.*"}},
        /* 14 */ {{667, "*.wav"}, {668, "*.aif;*.snd"}, {670, "*.maud"}, {676, "*.*"}},
        /* 15 */ {{666, "*.*"}},
        /* 16 */ {{677, "*.txt"}, {666, "*.*"}},
        /* 17 */ {{678, "*.cfg"}, {666, "*.*"}},
    };
    static const std::vector<FilterDesc> kNone;
    return fileType >= 0 && fileType < 18 ? kTables[fileType] : kNone;
}

// 0x460FB0
FileReq::FileReq(std::string savedPathsKey) : key_(std::move(savedPathsKey))
{
    std::error_code ec;
    dir_ = std::filesystem::current_path(ec).string();   // GetCurrentDirectory
    if (!dir_.empty() && dir_.back() != '/' && dir_.back() != '\\')
        dir_ += '/';
}

// 0x4618B0
void FileReq::LoadInitialDir()
{
    if (dirLoaded_)
        return;
    dir_ = med::SavedPaths::load(key_);
    dirLoaded_ = true;
}

// 0x461670
void FileReq::OnFileChosen(const std::string& path)
{
    name_ = NameOf(path);   // from nFileOffset
    dir_ = DirOf(path);
    med::SavedPaths::save(key_, dir_);
}

std::string FileReq::FullPath() const
{
    return dir_ + name_;
}

// 0x461390
void FileReq::SetPath(const std::string& path)
{
    const std::string d = DirOf(path);
    if (!d.empty())
        dir_ = d;
    name_ = NameOf(path);
}

// 0x461230 (sub_4DF9CF is taken as isalnum: '.' is replaced too, and the
// callers add the extension after, AddDefaultExtension)
void FileReq::SetFileNameSanitized(const std::string& path)
{
    const std::string d = DirOf(path);
    if (!d.empty())
        dir_ = d;
    const std::string n = NameOf(path);
    name_.clear();
    for (size_t i = 0; i < n.size() && i < 260; i++) {
        const unsigned char ch = static_cast<unsigned char>(n[i]);
        if (std::isalnum(ch) || ch >= 128 || std::strchr(" $%'-_@~`!()^#&+,;=[]", ch))
            name_ += char(ch);
        else
            name_ += '_';
    }
}

// 0x461490
void FileReq::AddDefaultExtension()
{
    if (name_.find('.') != std::string::npos)
        return;
    const std::vector<FilterDesc>& t = GetFilterTable(fileType_);
    if (t.empty())
        return;
    // the selected filter (nFilterIndex, 1-based), the custom filter when 0
    const int i = filterIndex_ > 0 ? filterIndex_ - 1 : 0;
    if (i >= int(t.size()))
        return;
    const char* pattern = t[size_t(i)].pattern;   // "*.wav;..."
    if (std::strlen(pattern) < 2 || pattern[2] == '*')
        return;   // "*.*"
    for (const char* q = pattern + 1; *q && *q != ';'; ++q)
        name_ += *q;   // ".wav"
}

// 0x4618F0
bool FileReq::SetFileAndCheck(int flags, const std::string& path)
{
    LoadInitialDir();
    flags_ = flags;
    fileType_ = -1;
    name_ = NameOf(path);
    dir_ = DirOf(path);
    med::SavedPaths::save(key_, dir_);
    std::ifstream f(FullPath(), std::ios::binary);   // fopen "rb"
    return bool(f);
}

void FileReq::request(bool save, const std::string& title, int fileType, const std::string& defExt,
                      std::function<void(bool)> done, int flags)
{
    (void)title;   // SDL's dialogs take no title (SDL_ShowFileDialogWithProperties could)
    LoadInitialDir();
    flags_ = flags;
    fileType_ = fileType;
    defExt_ = defExt;
    // 0x460DC0 buildFilterString: {name, pattern} pairs (SDL's form)
    auto* p = new Pending;
    for (const FilterDesc& f : GetFilterTable(fileType)) {
        p->names.push_back(med::loadStr(f.nameString));
        p->patterns.push_back(SdlPattern(f.pattern));
    }
    for (size_t i = 0; i < p->names.size(); i++)
        p->filters.push_back({p->names[i].c_str(), p->patterns[i].c_str()});
    p->done = [this, save, done = std::move(done)](const std::string& path, int filter) {
        if (filter >= 0)
            filterIndex_ = filter + 1;   // +1128 = nFilterIndex
        if (path.empty()) {
            done(false);
            return;
        }
        OnFileChosen(path);
        if (save && name_.find('.') == std::string::npos) {
            if (!defExt_.empty())
                name_ += "." + defExt_;   // lpstrDefExt
            else
                AddDefaultExtension();
        }
        done(true);
    };
    const std::string at = save ? dir_ + name_ : dir_;
    const SDL_DialogFileFilter* filters = p->filters.empty() ? nullptr : p->filters.data();
    if (save)
        SDL_ShowSaveFileDialog(Answered, p, TheApp().window, filters, int(p->filters.size()), at.empty() ? nullptr : at.c_str());
    else
        SDL_ShowOpenFileDialog(Answered, p, TheApp().window, filters, int(p->filters.size()), at.empty() ? nullptr : at.c_str(),
                               false);
}

// 0x461A30
void FileReq::RequestLoad(const std::string& title, int fileType, const std::string& defExt, std::function<void(bool)> done,
                          int flags)
{
    request(false, title, fileType, defExt, std::move(done), flags);
}

void FileReq::RequestSave(const std::string& title, int fileType, const std::string& defExt, std::function<void(bool)> done,
                          int flags)
{
    request(true, title, fileType, defExt, std::move(done), flags);
}

} // namespace framework
