// CDDSPGuiFileDialog (third_party/highlife DDSP/DDSPGuiFileDialog.h), libmed's
// own: upstream's .cpp drove GetOpenFileName / GetSaveFileName and joined a
// multiple selection's names with '\'. Here the program's file dialog is
// asked (med::hlgui::Host::fileDialog, through HighLifeWin32's questions:
// the answer comes when the editor's message is delivered again) and the
// full paths it gives are kept as they are.
#include "HighLife/HighLifeWin32.h"

#include "DDSPGuiFileDialog.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace {

// "Name\0*.ext\0Name\0*.a;*.b\0\0" -> (name, patterns) pairs.
std::vector<std::pair<std::string, std::string>> ParseFilter(const char* filter)
{
    std::vector<std::pair<std::string, std::string>> out;
    if (!filter)
        return out;
    const char* p = filter;
    while (*p) {
        std::string name = p;
        p += name.size() + 1;
        if (!*p)
            break;
        std::string pattern = p;
        p += pattern.size() + 1;
        out.emplace_back(std::move(name), std::move(pattern));
    }
    return out;
}

void Copy(char* dst, const std::string& src)
{
    const size_t n = std::min(src.size(), size_t(MAX_PATH - 1));
    std::memcpy(dst, src.data(), n);
    dst[n] = 0;
}

} // namespace

CDDSPGuiFileDialog::CDDSPGuiFileDialog(void)
{
    num_opened_files = 0;
    open_filenames[0][0] = 0;
}

CDDSPGuiFileDialog::~CDDSPGuiFileDialog(void) {}

int CDDSPGuiFileDialog::SaveFileDialog(HWND const, char* title, char* filename, char* filter, char* default_extension,
                                       char*)
{
    med::hlgui::FileRequest r;
    r.save = true;
    r.title = title ? title : "";
    r.filters = ParseFilter(filter);
    r.defaultName = filename ? filename : "";
    r.defaultExtension = default_extension ? default_extension : "";
    const std::vector<std::string> paths = med::hlwin::AskFiles(r);
    if (paths.empty() || !filename)
        return 0;
    std::string path = paths[0];
    // GetSaveFileName's lpstrDefExt: added when the name has no extension
    if (!r.defaultExtension.empty()) {
        const size_t slash = path.find_last_of("/\\");
        const size_t dot = path.find_last_of('.');
        if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
            path += "." + r.defaultExtension;
    }
    Copy(filename, path);
    return 1;
}

int CDDSPGuiFileDialog::OpenFileDialog(HWND const, char* title, char*, char* filter, char* default_extension, char*,
                                       bool const allow_multi)
{
    med::hlgui::FileRequest r;
    r.multiple = allow_multi;
    r.title = title ? title : "";
    r.filters = ParseFilter(filter);
    r.defaultExtension = default_extension ? default_extension : "";
    const std::vector<std::string> paths = med::hlwin::AskFiles(r);
    num_opened_files = 0;
    for (const std::string& p : paths) {
        if (num_opened_files >= MAX_FILES)
            break;
        Copy(open_filenames[num_opened_files++], p);
    }
    return num_opened_files > 0 ? 1 : 0;
}

int CDDSPGuiFileDialog::GetOpenFileCount()
{
    return num_opened_files;
}

char* CDDSPGuiFileDialog::GetFileName(int const index)
{
    return open_filenames[index];
}
