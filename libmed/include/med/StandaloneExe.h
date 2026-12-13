// "Save as standalone executable": MED's microplayer.exe (beside the
// program, med/Paths.h getExecutableDir) with the module file appended and
// a 24-byte trailer.
#pragma once

#include <cstdint>
#include <string>

namespace med {

// The trailer, 24 bytes, at the very end of the written file.
struct StandaloneExeTrailer {
    char magic[16];      // +0  "JoinMagicHeader!" (no NUL)
    uint32_t exeSize;    // +16 bytes of microplayer.exe (little-endian)
    uint32_t dataSize;   // +20 bytes of the module file
};
static_assert(sizeof(StandaloneExeTrailer) == 24);

// 0x4477F0: writes outExe = microplayer.exe + modFile + trailer, copying
// byte by byte (fgetc/fputc). False, with a debugTrace line ("Couldn't open
// executable %s!\n", "Couldn't open player %s!\n", "Couldn't open MOD file
// (%s)!\n"), when a file cannot be opened; also traces "Executable size =
// %d\n" and "Data file size = %d\n". On failure the files already opened
// are closed; the partly written outExe is left on disk.
bool io_makeStandaloneExecutable(const std::string& outExe, const std::string& modFile);

} // namespace med
