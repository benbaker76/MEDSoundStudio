// UTF-8 std::string <-> std::filesystem::path for the VST layer (MED used
// QString paths; std::string carries UTF-8 here). New code, private.
#pragma once

#include <filesystem>
#include <string>

namespace med::vstpath {

inline std::filesystem::path fromUtf8(const std::string& s) {
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

inline std::string toUtf8(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}

// QFileInfo::absoluteFilePath / QDir::fromNativeSeparators: '/' separators.
inline std::string toQtPath(const std::filesystem::path& p) {
    std::string s = toUtf8(p);
    for (char& c : s)
        if (c == '\\') c = '/';
    return s;
}

// QDir::toNativeSeparators.
inline std::string toNative(std::string s) {
#if defined(_WIN32)
    for (char& c : s)
        if (c == '/') c = '\\';
#endif
    return s;
}

// QString::toLower for the cache keys (ASCII; MED's paths came through
// toLatin1 anyway).
inline std::string toLower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// A plugin's binary: on macOS a VST 2 plugin is a bundle (Name.vst/, its
// code in Contents/MacOS/); elsewhere the file itself.
inline bool isBundle(const std::filesystem::path& p) {
#if defined(__APPLE__)
    std::error_code ec;
    std::string ext = toUtf8(p.extension());
    for (char& c : ext) c = char((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    return ext == ".vst" && std::filesystem::is_directory(p, ec);
#else
    (void)p;
    return false;
#endif
}

inline std::filesystem::path binaryOf(const std::filesystem::path& p) {
    if (!isBundle(p)) return p;
    std::error_code ec;
    const std::filesystem::path macos = p / "Contents" / "MacOS";
    const std::filesystem::path named = macos / p.stem();
    if (std::filesystem::is_regular_file(named, ec)) return named;
    for (std::filesystem::directory_iterator it(macos, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) return it->path();
    return p;
}

}  // namespace med::vstpath
