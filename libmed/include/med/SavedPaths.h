// SavedPaths (0x460C50 / 0x4617B0): the last directory used per file
// requester, stored as REG_SZ values of the app key's "SavedPaths" subkey
// (RegistryStore in the port; med/MEDRegistryKey.h).
#pragma once

#include <string>

namespace med {

class SavedPaths {
public:
    // 0x460C50: opens <app key>/SavedPaths (created if missing) and writes
    // `path` as value `key`. Does nothing without an app key.
    static void save(const std::string& key, const std::string& path);
    // 0x4617B0: the stored path, "" if none. (MED returned a static
    // buffer, g_savedPathBuf DC7EA8.)
    static std::string load(const std::string& key);
};

} // namespace med
