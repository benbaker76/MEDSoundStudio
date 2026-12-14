// SharedLibrary: LoadLibraryW / dlopen in place of the QLibrary MED's VST
// host used. New code, no MED address.
#include "Vst/SharedLibrary.h"
#include "Vst/VstPaths.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <utility>

namespace med {

SharedLibrary::~SharedLibrary() { unload(); }

SharedLibrary::SharedLibrary(SharedLibrary&& o) noexcept
    : handle_(std::exchange(o.handle_, nullptr)), path_(std::move(o.path_)), error_(std::move(o.error_)) {}

SharedLibrary& SharedLibrary::operator=(SharedLibrary&& o) noexcept {
    if (this != &o) {
        unload();
        handle_ = std::exchange(o.handle_, nullptr);
        path_ = std::move(o.path_);
        error_ = std::move(o.error_);
    }
    return *this;
}

bool SharedLibrary::load(const std::string& path) {
    unload();
    path_ = path;
    error_.clear();
#if defined(_WIN32)
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wide(n > 0 ? size_t(n) : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), n);
    HMODULE h = LoadLibraryW(wide.c_str());
    if (!h) {
        error_ = "LoadLibrary failed (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    handle_ = reinterpret_cast<void*>(h);
#else
    // a macOS bundle (Name.vst/): its binary
    handle_ = dlopen(vstpath::toUtf8(vstpath::binaryOf(vstpath::fromUtf8(path))).c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle_) {
        const char* e = dlerror();
        error_ = e ? e : "dlopen failed";
        return false;
    }
#endif
    return true;
}

void SharedLibrary::unload() {
    if (!handle_) return;
#if defined(_WIN32)
    FreeLibrary(reinterpret_cast<HMODULE>(handle_));
#else
    dlclose(handle_);
#endif
    handle_ = nullptr;
}

void* SharedLibrary::resolve(const char* symbol) const {
    if (!handle_) return nullptr;
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(handle_), symbol));
#else
    return dlsym(handle_, symbol);
#endif
}

}  // namespace med
