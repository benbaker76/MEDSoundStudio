#include "mainwin/SongFileState.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace mainwin {

// 0x447540
const std::string& SongFileState::buildFullPath()
{
    fullPath = dir + fileName;
    return fullPath;
}

void SongFileState::setPath(const std::string& path)
{
    const std::filesystem::path p(path);
    dir = p.has_parent_path() ? p.parent_path().string() + std::string(1, std::filesystem::path::preferred_separator)
                              : std::string();
    fileName = p.filename().string();
    buildFullPath();
}

void SongFileState::opened()
{
    filterIndex = 1;
    saveType = 0;
    char id[3] = {};
    if (std::FILE* f = std::fopen(buildFullPath().c_str(), "rb")) {
        imported = std::fread(id, 1, sizeof id, f) != sizeof id || std::memcmp(id, "MMD", sizeof id) != 0;
        std::fclose(f);
    }
}

std::string SongFileState::saveName()
{
    if (fileName.empty())
        return "Untitled.med";
    if (!imported)
        return buildFullPath();
    std::filesystem::path p(buildFullPath());
    if (isSongFileName(fileName))
        p.replace_extension(".med");
    else
        p += ".med";   // an Amiga name such as "mod.title"
    return p.string();
}

bool isSongFileName(const std::string& path)
{
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    for (const char* e : {".med", ".mmd0", ".mmd1", ".mmd2", ".mmd3", ".mmdc", ".omed", ".mod", ".s3m", ".xm", ".it",
                          ".mid", ".midi"})
        if (ext == e)
            return true;
    return false;
}

SongFileState& SongFile()
{
    static SongFileState s;
    return s;
}

SongFileState& InstrumentFile()
{
    static SongFileState s;
    return s;
}

} // namespace mainwin
