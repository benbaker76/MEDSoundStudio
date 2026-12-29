// SongFileState: MED's FileReq instances for the module and instrument
// files (g_songFile 0xDC5608, g_instrumentFile 0xDC5A88): the directory and
// name last chosen, and what the save requester's filter list said. Here
// the file choosers are SDL's (FileDialogs.h); the state they leave is kept
// as MED read it back.
#pragma once

#include <cstdint>
#include <string>

namespace mainwin {

struct SongFileState {
    std::string dir;            // +345 (with its trailing separator)
    std::string fileName;       // +867 ("" = no file: File/Save asks for one)
    std::string fullPath;       // +606 (buildFullPath)
    int filterIndex = 1;        // +1128 nFilterIndex (1-based, FileReq::getFilterIndex 0x461220)
    bool saveAsFlag = false;    // +1132 (g_songFile_saveAsFlag 0xDC5A74)
    int saveType = 0;           // +1136 the save filter list: 0 several songs, 1 one song
    uint8_t saveOptionByte = 0; // DC5A80 (the requester's pack option; MED's hook dialog, not here)
    int saveFormat = 0;         // DC5A84 (the requester's format option; MED's hook dialog, not here)

    bool imported = false;      // (port) the file is not a MED module: Save asks where to

    // 0x447540: dir + fileName.
    const std::string& buildFullPath();
    // 0x447590
    int getSaveType() const { return saveType; }
    // 0x4475A0
    void clearFileName() { fileName.clear(); }
    // 0x4475C0
    void setFlag1132() { saveAsFlag = true; }
    // FileReq::setFileAndCheck (0x4618F0)'s effect: dir and name from a path.
    void setPath(const std::string& path);
    // (port) A song was opened from the file: Save writes a MED module with
    // everything in it. MED kept the Open requester's filter index, which
    // Save read against its own list ("All files" lost the samples), and
    // wrote MED data over an opened .mod or .xm.
    void opened();
    // (port) The name Save As offers: the file's, as a .med when imported.
    std::string saveName();
};

// (port) Has the name the extension of a song MED loads?
bool isSongFileName(const std::string& path);

SongFileState& SongFile();         // g_songFile
SongFileState& InstrumentFile();   // g_instrumentFile

} // namespace mainwin
