// MED's file requesters (FileReq, 1152 bytes: an OPENFILENAMEA, the
// directory +345 and file name +867, the filter index +1128, the
// SavedPaths key +1140). MED had one per kind of file (the song's is
// g_songFile, SongFileState 0xDC5608), each remembering its directory in
// the registry (SavedPaths "FR_SONG" ...) and its last filter. Here the
// dialogs are SDL3's (asynchronous: the answer comes to a callback on the
// UI thread); filters, directories and names behave as MED's.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace framework {

class FileReq {
public:
    // The requesters, in MED's order (initFileTypeNames 0x461030: key names
    // off_D532A4..).
    enum class Kind { Song, Sample, RecSample, IPoolDir, IList, PrgKeys, Settings, MidiPatchNames, MidiMsg, Count };
    static FileReq& Get(Kind k);

    // One filter: a language string id for its name, MED's pattern ("*.wav;*.aif").
    struct FilterDesc {
        int nameString;
        const char* pattern;
    };
    // 0x460D00: the filter table of a file type (0..17; 8 has none: empty).
    static const std::vector<FilterDesc>& GetFilterTable(int fileType);

    // 0x460FB0: the directory is the current one, no file name.
    explicit FileReq(std::string savedPathsKey);

    // 0x461A30 requestLoad(owner, flags, title, fileType, defExt):
    // GetOpenFileName (OFN_FILEMUSTEXIST) for `fileType`'s filters, from
    // the remembered directory, the last filter selected. `done(true)` when
    // a file was chosen (FullPath() is it, its directory is remembered).
    // MED's call returned the answer; here `done` gets it.
    void RequestLoad(const std::string& title, int fileType, const std::string& defExt, std::function<void(bool ok)> done,
                     int flags = 0);
    // The same with GetSaveFileName (MED's save requesters, in the app
    // module, used this object's fields the same way); the name proposed is
    // FileName(); a name without extension gets the filter's (AddDefaultExtension).
    void RequestSave(const std::string& title, int fileType, const std::string& defExt, std::function<void(bool ok)> done,
                     int flags = 0);
    // 0x4618F0 setFileAndCheck: no requester: takes `path` as chosen,
    // remembers its directory, true when the file opens for reading.
    bool SetFileAndCheck(int flags, const std::string& path);

    // 0x461220: OPENFILENAME's nFilterIndex (1-based; 0 none).
    int GetFilterIndex() const { return filterIndex_; }
    // 0x461230: the directory from the path; the name with the characters a
    // file name may not have replaced by '_'.
    void SetFileNameSanitized(const std::string& path);
    // 0x461390: directory and name from the path.
    void SetPath(const std::string& path);
    // 0x461490: a name without '.' gets the selected filter's first extension (not for "*.*").
    void AddDefaultExtension();
    // 0x4618B0: once, the directory from SavedPaths.
    void LoadInitialDir();
    // 0x461670: the chosen path split into directory and name; the
    // directory saved under the key.
    void OnFileChosen(const std::string& path);

    // SongFileState::buildFullPath (0x447540): directory + name.
    std::string FullPath() const;
    const std::string& Dir() const { return dir_; }
    const std::string& FileName() const { return name_; }
    void ClearFileName() { name_.clear(); }   // SongFileState::clearFileName 0x4475A0
    int Flags() const { return flags_; }      // SongFileState::getSaveType 0x447590 (+1136)
    const std::string& Key() const { return key_; }

private:
    void request(bool save, const std::string& title, int fileType, const std::string& defExt,
                 std::function<void(bool)> done, int flags);
    bool dirLoaded_ = false;   // +0
    std::string dir_;          // +345
    std::string name_;         // +867
    int filterIndex_ = 0;      // +1128 (and the OPENFILENAME's +25)
    int fileType_ = -1;        // the filters of the last request (+13)
    std::string defExt_;       // lpstrDefExt (+61)
    int flags_ = 0;            // +1136
    std::string key_;          // +1140
};

} // namespace framework
