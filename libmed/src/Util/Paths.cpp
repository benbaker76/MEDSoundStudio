#include "med/Paths.h"
#include "med/Host.h"

#include <atomic>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <system_error>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace med {

namespace {

std::mutex g_exeDirLock;
std::optional<std::filesystem::path> g_exeDir;   // MED: static char Filename[512] (+ cached flag)

// The program file, as GetModuleFileName(0) gave it.
std::filesystem::path queryExecutable()
{
    std::error_code ec;
#if defined(__linux__)
    std::filesystem::path p = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec)
        return p;
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof buf;
    if (_NSGetExecutablePath(buf, &size) == 0)
        return std::filesystem::path(buf);
#endif
    // Elsewhere (Windows builds included) the host is expected to call
    // setExecutableDir; the working directory is the fallback.
    return std::filesystem::current_path(ec) / "MED";
}

} // namespace

// 0x447730
const std::filesystem::path& getExecutableDir()
{
    std::lock_guard<std::mutex> lk(g_exeDirLock);
    if (!g_exeDir) {
        std::filesystem::path exe = queryExecutable();
        debugTrace("Executable filename is %s\n", exe.string().c_str());
        // Cut after the last separator: the directory keeps its trailing one.
        g_exeDir = exe.parent_path() / "";
        debugTrace("Executable path is %s\n", g_exeDir->string().c_str());
    }
    return *g_exeDir;
}

void setExecutableDir(const std::filesystem::path& dir)
{
    std::lock_guard<std::mutex> lk(g_exeDirLock);
    g_exeDir = dir / "";
}

// 0x4476E0: _tempnam(getenv("TEMP"), "MED"). _tempnam fell back to the
// system temporary directory when TEMP was unset; the name is one that does
// not exist yet.
std::filesystem::path makeTempFileName()
{
    std::error_code ec;
    std::filesystem::path dir;
    if (const char* temp = std::getenv("TEMP"); temp && *temp && std::filesystem::is_directory(temp, ec))
        dir = temp;
    else
        dir = std::filesystem::temp_directory_path(ec);

    static std::atomic<uint32_t> counter{0};
    static const uint32_t seed = std::random_device{}();
    std::filesystem::path name;
    do {
        uint32_t n = seed + counter.fetch_add(1);
        name = dir / ("MED" + std::to_string(n % 0x7FFFFFFFu));
    } while (std::filesystem::exists(name, ec));

    debugTrace("Using temporary file %s\n", name.string().c_str());
    return name;
}

} // namespace med
