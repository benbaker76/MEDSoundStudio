// SharedLibrary: LoadLibrary / dlopen behind one small class, in place of the
// QLibrary MED's VST host used (VSTPlugin ctor 0x4D4E20, probePlugin
// 0x4D3880: load, resolve "VSTPluginMain" / "main" / "workspaceVST",
// unload). New code, no MED address.
#pragma once

#include <string>

namespace med {

class SharedLibrary {
public:
    SharedLibrary() = default;
    explicit SharedLibrary(const std::string& path) { load(path); }
    ~SharedLibrary();
    SharedLibrary(const SharedLibrary&) = delete;
    SharedLibrary& operator=(const SharedLibrary&) = delete;
    SharedLibrary(SharedLibrary&& o) noexcept;
    SharedLibrary& operator=(SharedLibrary&& o) noexcept;

    // LoadLibraryW (UTF-8 path widened) / dlopen(RTLD_NOW | RTLD_LOCAL).
    bool load(const std::string& path);
    void unload();
    bool isLoaded() const { return handle_ != nullptr; }
    // GetProcAddress / dlsym; nullptr if absent.
    void* resolve(const char* symbol) const;
    const std::string& path() const { return path_; }
    const std::string& errorString() const { return error_; }

private:
    void* handle_ = nullptr;
    std::string path_;
    std::string error_;
};

}  // namespace med
