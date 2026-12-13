// The application's registry key (g_app+264, a MEDRegistryKey on
// "HKEY_CURRENT_USER/Software/RBF Software/MED SoundStudio <ver>") and the
// small io.config functions that use it directly: the language DLL choice
// and the most-recently-used file lists. In the port the key lives in the
// RegistryStore settings file (med/MEDRegistryKey.h).
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace med {

class MEDRegistryKey;

// g_app+264 (AppState::regKey). nullptr until the program opened it
// (OctaMEDApp's constructor).
MEDRegistryKey* appRegistryKey();
void setAppRegistryKey(std::unique_ptr<MEDRegistryKey> key);

// 0x449360 cmd_setLanguageGerman: LanguageDLL = "oct_de.dll".
void cmd_setLanguageGerman();
// 0x449390 cmd_setLanguageFrench: LanguageDLL = "oct_fr.dll".
void cmd_setLanguageFrench();
// 0x4493C0 cmd_setLanguageEnglish: deletes LanguageDLL.
void cmd_setLanguageEnglish();
// Port: the LanguageDLL value ("" = English), read by the program at
// startup to choose its translation.
std::string languageDll();

// MRU lists: key <app key>/MRU_<listId>, values "1".."10" (REG_SZ); the
// empty values are skipped when reading.
constexpr int MruMaxEntries = 10;
// MED's File menu showed the first 7.
constexpr int MruMenuEntries = 7;
// 0x4B8C60 mru_updateMenu, without the menu: reads the list (the key is
// created if missing), moves or inserts a non-empty `newPath` at the
// front (equal entries removed), writes "1".."10" back ("" past the end),
// and returns the stored list (at most 10). MED then rebuilt the File menu
// items 0x7000.. ("&%d %s", at most 7, with a separator 0x700F) above item
// 40005; the program does that from the returned list.
std::vector<std::string> mru_update(int listId, const std::string& newPath);
// Port: the list as stored (the reading half of 0x4B8C60).
std::vector<std::string> mru_list(int listId);
// 0x4B93C0: entry `index` (0-based, into the non-empty values) of the
// list, "" if none.
std::string mru_getEntry(int listId, int index);

} // namespace med
