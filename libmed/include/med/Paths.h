// Where MED's files live: the program's directory (MED.cfg, ProgKeys.cfg,
// microplayer.exe, Patchnames/ ... are looked up beside the program) and
// temporary files.
#pragma once

#include <filesystem>

namespace med {

// 0x447730: the directory of the running program, with a trailing
// separator (MED: GetModuleFileName cut after the last '\\', cached in a
// static 512-byte buffer, both logged with debugTrace "Executable filename
// is %s\n" / "Executable path is %s\n"). Computed once.
const std::filesystem::path& getExecutableDir();

// Lets the host say where the program is (argv[0] / SDL_GetBasePath) before
// the first getExecutableDir() call; otherwise the platform's own query.
void setExecutableDir(const std::filesystem::path& dir);

// 0x4476E0: a fresh temporary file name (MED: _tempnam(getenv("TEMP"),
// prefix) copied into the caller's buffer; logged "Using temporary file
// %s\n"). Only the name: the file is not created.
std::filesystem::path makeTempFileName();

} // namespace med
