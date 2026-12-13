#include "framework/FolderReq.h"

#include "App.h"

#include <med/SavedPaths.h>

#include <SDL3/SDL.h>

#include <array>
#include <memory>

namespace framework {

namespace {

struct Pending {
    std::function<void(const std::string&)> done;
};

void SDLCALL Answered(void* user, const char* const* files, int)
{
    auto* p = static_cast<Pending*>(user);
    std::string path = files && files[0] ? files[0] : "";
    slint::invoke_from_event_loop([p, path] {
        std::unique_ptr<Pending> own(p);
        own->done(path);
    });
}

void ShowFolder(const std::string& at, std::function<void(const std::string&)> done)
{
    auto* p = new Pending{std::move(done)};
    SDL_ShowOpenFolderDialog(Answered, p, TheApp().window, at.empty() ? nullptr : at.c_str(), false);
}

} // namespace

// 0xB55A80 init_g_folderBrowsers (keys from FolderReq::initKeyNames 0x4615E0)
FolderReq& FolderReq::Get(Kind k)
{
    static std::array<FolderReq, size_t(Kind::Count)> reqs = {
        FolderReq("DR_IPOOLDIR"), FolderReq("DR_DEFMODDIR"), FolderReq("DR_DEFINSTRDIR"), FolderReq("DR_DEFEXTDIR")};
    return reqs[size_t(k)];
}

// 0x461C50 (browseCallback 0x461550 selected path_ in the dialog: here its start)
void FolderReq::Browse(const std::string& title, std::function<void(bool)> done)
{
    (void)title;
    if (!loaded_) {
        path_ = med::SavedPaths::load(GetKeyName());
        loaded_ = true;
    }
    ShowFolder(path_, [this, done = std::move(done)](const std::string& path) {
        if (path.empty()) {
            done(false);
            return;
        }
        path_ = path;   // SHGetPathFromIDList
        med::SavedPaths::save(GetKeyName(), path_);
        done(true);
    });
}

// 0x457830
void FolderReq::BrowseDirectory(const std::string& initial, std::function<void(const std::string&)> done)
{
    ShowFolder(initial, std::move(done));
}

} // namespace framework
