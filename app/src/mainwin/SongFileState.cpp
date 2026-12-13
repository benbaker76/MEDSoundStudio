#include "mainwin/SongFileState.h"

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
