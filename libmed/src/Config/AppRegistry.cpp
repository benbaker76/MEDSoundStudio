// The app registry key's small users: language DLL choice and the MRU
// lists (0x449360..0x4493C0, 0x4B8C60, 0x4B93C0).
#include "med/AppRegistry.h"

#include "med/AppState.h"
#include "med/MEDRegistryKey.h"

#include <string>

namespace med {

MEDRegistryKey* appRegistryKey()
{
    return app().regKey.get();
}

void setAppRegistryKey(std::unique_ptr<MEDRegistryKey> key)
{
    app().regKey = std::move(key);
}

// 0x449360
void cmd_setLanguageGerman()
{
    if (MEDRegistryKey* k = appRegistryKey())
        k->setString("LanguageDLL", "oct_de.dll");
}

// 0x449390
void cmd_setLanguageFrench()
{
    if (MEDRegistryKey* k = appRegistryKey())
        k->setString("LanguageDLL", "oct_fr.dll");
}

// 0x4493C0
void cmd_setLanguageEnglish()
{
    if (MEDRegistryKey* k = appRegistryKey())
        k->deleteValue("LanguageDLL");
}

std::string languageDll()
{
    MEDRegistryKey* k = appRegistryKey();
    return k ? k->getString("LanguageDLL") : std::string();
}

namespace {

std::string mruKeyName(int listId)
{
    return "MRU_" + std::to_string(listId);
}

// The reading loop both MRU functions share: values "1".."10", the empty
// ones skipped.
std::vector<std::string> readMru(MEDRegistryKey& k)
{
    std::vector<std::string> list;
    for (int i = 1; i <= MruMaxEntries; ++i) {
        std::string s = k.getString(std::to_string(i));
        if (!s.empty())
            list.push_back(s);
    }
    return list;
}

} // namespace

std::vector<std::string> mru_list(int listId)
{
    MEDRegistryKey* app = appRegistryKey();
    if (!app)
        return {};
    MEDRegistryKey k(*app, mruKeyName(listId));
    if (!k.isOpen())
        return {};
    return readMru(k);
}

// 0x4B8C60 (the registry half; see the header)
std::vector<std::string> mru_update(int listId, const std::string& newPath)
{
    MEDRegistryKey* app = appRegistryKey();
    if (!app)
        return {};
    MEDRegistryKey k(*app, mruKeyName(listId));
    if (!k.isOpen() && !k.create())
        return {};
    std::vector<std::string> list = readMru(k);
    if (!newPath.empty()) {
        for (int i = int(list.size()) - 1; i >= 0; --i) {
            if (list[size_t(i)] == newPath)
                list.erase(list.begin() + i);
        }
        list.push_back(std::string());
        for (size_t i = list.size() - 1; i > 0; --i)
            list[i] = list[i - 1];
        list[0] = newPath;
    }
    for (size_t i = 0; i < size_t(MruMaxEntries); ++i)
        k.setString(std::to_string(i + 1), i < list.size() ? list[i] : std::string());
    if (list.size() > size_t(MruMaxEntries))
        list.resize(size_t(MruMaxEntries));
    return list;
}

// 0x4B93C0
std::string mru_getEntry(int listId, int index)
{
    std::vector<std::string> list = mru_list(listId);
    if (index < 0 || size_t(index) >= list.size())
        return std::string();
    return list[size_t(index)];
}

} // namespace med
