// SavedPaths (0x460C50 / 0x4617B0): the last directory per file requester,
// under <app key>/SavedPaths.
#include "med/SavedPaths.h"

#include "med/AppRegistry.h"
#include "med/MEDRegistryKey.h"

namespace med {

// 0x460C50
void SavedPaths::save(const std::string& key, const std::string& path)
{
    MEDRegistryKey* app = appRegistryKey();
    if (!app)
        return;
    MEDRegistryKey k(*app, "SavedPaths");
    if (k.isOpen() || k.create())
        k.setString(key, path);
}

// 0x4617B0
std::string SavedPaths::load(const std::string& key)
{
    std::string r;  // g_savedPathBuf DC7EA8, emptied first
    MEDRegistryKey* app = appRegistryKey();
    if (!app)
        return r;
    MEDRegistryKey k(*app, "SavedPaths");
    if (k.isOpen())
        r = k.getString(key);
    return r;
}

} // namespace med
