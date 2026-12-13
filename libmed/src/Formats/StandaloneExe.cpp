#include "med/StandaloneExe.h"

#include "med/Host.h"
#include "med/Paths.h"

#include <cstdio>
#include <cstring>

namespace med {

namespace {

void putLE32(uint8_t* p, uint32_t v)
{
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
    p[2] = uint8_t(v >> 16);
    p[3] = uint8_t(v >> 24);
}

} // namespace

// 0x4477F0. MED copied with `while (!feof(in)) fputc(fgetc(in), out)`, so
// each copy ends with one extra 0xFF byte (fgetc's EOF) that is counted in
// the trailer's size too. Kept: microplayer.exe reads what MED wrote.
bool io_makeStandaloneExecutable(const std::string& outExe, const std::string& modFile)
{
    FILE* out = std::fopen(outExe.c_str(), "wb");
    if (!out) {
        debugTrace("Couldn't open executable %s!\n", outExe.c_str());
        return false;
    }
    const std::string player = (getExecutableDir() / "microplayer.exe").string();
    FILE* exe = std::fopen(player.c_str(), "rb");
    if (!exe) {
        debugTrace("Couldn't open player %s!\n", player.c_str());
        std::fclose(out);
        return false;
    }
    FILE* mod = std::fopen(modFile.c_str(), "rb");
    if (!mod) {
        debugTrace("Couldn't open MOD file (%s)!\n", modFile.c_str());
        std::fclose(out);
        std::fclose(exe);
        return false;
    }
    int exeSize = 0;
    for (; !std::feof(exe); ++exeSize)
        std::fputc(uint8_t(std::fgetc(exe)), out);
    debugTrace("Executable size = %d\n", exeSize);
    std::fclose(exe);
    int dataSize = 0;
    for (; !std::feof(mod); ++dataSize)
        std::fputc(uint8_t(std::fgetc(mod)), out);
    debugTrace("Data file size = %d\n", dataSize);
    std::fclose(mod);

    uint8_t trailer[sizeof(StandaloneExeTrailer)];
    std::memcpy(trailer, "JoinMagicHeader!", 16);
    putLE32(trailer + 16, uint32_t(exeSize));
    putLE32(trailer + 20, uint32_t(dataSize));
    std::fwrite(trailer, sizeof trailer, 1, out);
    std::fclose(out);
    return true;
}

} // namespace med
