// MED's folder requesters (FolderReq, 564 bytes: a BROWSEINFOA, the path
// +297, the SavedPaths key +560; four of them at 0xDC4D38, init_g_folderBrowsers
// 0xB55A80: "DR_IPOOLDIR", "DR_DEFMODDIR", "DR_DEFINSTRDIR", "DR_DEFEXTDIR").
// SHBrowseForFolder becomes SDL3's folder dialog, opened at the remembered
// path; the answer comes to a callback on the UI thread.
#pragma once

#include <functional>
#include <string>

namespace framework {

class FolderReq {
public:
    enum class Kind { IPoolDir, DefModDir, DefInstrDir, DefExtDir, Count };
    static FolderReq& Get(Kind k);

    explicit FolderReq(std::string key) : key_(std::move(key)) {}

    // 0x461C50: the folder dialog (title as given); `done(true)` with Path()
    // the folder chosen, which is also saved under the key.
    void Browse(const std::string& title, std::function<void(bool ok)> done);
    // 0x461630 getKeyName (FolderReq::initKeyNames 0x4615E0 set the defaults).
    const std::string& GetKeyName() const { return key_; }
    const std::string& Path() const { return path_; }
    void SetPath(const std::string& p) { path_ = p; }

    // browseFolderCallback (0x457830): the other folder dialog MED had,
    // "Select Directory" opened at `initial` (g_browseFolderPath).
    static void BrowseDirectory(const std::string& initial, std::function<void(const std::string& path)> done);

private:
    bool loaded_ = false;   // +0
    std::string path_;      // +297
    std::string key_;       // +560
};

} // namespace framework
