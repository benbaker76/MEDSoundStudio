// MED's language strings (loadStr, 0x4B35A0): the STRINGTABLE of MED.exe,
// or of oct_de.dll / oct_fr.dll when the language is German or French (the
// LanguageDLL registry value; LangDlg 192). generated/Strings.cpp holds them.
#pragma once

#include <string>

namespace strings {

enum class Language { English, German, French };

// The string, nullptr if the table has none.
const char* Lookup(Language lang, int id);

void SetLanguage(Language lang);
Language CurrentLanguage();
// The current language's string; English when it has none; "#id" else.
std::string Get(int id);

} // namespace strings
