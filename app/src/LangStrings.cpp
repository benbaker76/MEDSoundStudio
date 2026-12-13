#include "LangStrings.h"

namespace strings {

namespace {
Language g_language = Language::English;
}

void SetLanguage(Language lang) { g_language = lang; }
Language CurrentLanguage() { return g_language; }

std::string Get(int id)
{
    if (const char* s = Lookup(g_language, id))
        return s;
    if (const char* s = Lookup(Language::English, id))
        return s;
    return "#" + std::to_string(id);
}

} // namespace strings
