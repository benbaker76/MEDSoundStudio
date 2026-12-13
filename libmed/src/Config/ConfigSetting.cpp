// Named settings (typeutil / settings.cpp, 0x4C0EF0..0x4C2A00) and the
// five of them MED defined (static initializers 0xB556B0..0xB55C00).
#include "med/ConfigSetting.h"

#include "med/MEDRegistryKey.h"

#include <istream>
#include <ostream>
#include <sstream>
#include <typeinfo>

namespace med {

// ---------------------------------------------------------------------------
// ConfigSetting

// 0x432460
ConfigSetting::ConfigSetting(ConfigRegistry* registry_, const std::string& name_,
                             const std::string& description_, ConfigValue defVal)
    : value(defVal), defaultValue(defVal), description(description_), name(name_), registry(registry_)
{
    registry->registerSetting(this);
}

// 0x4323B0: frees its strings and values; the registry keeps no reference
// it would use after the static destructors ran.
ConfigSetting::~ConfigSetting() = default;

// 0x4580C0
void ConfigSetting::resetToDefault()
{
    value = defaultValue;
    registry->deleteValue(*this);
}

// 0x459320: MED copied the std::string at this+56, inside the name string
// at +36; the only string a ConfigSetting has there is its name.
std::string ConfigSetting::getName() const
{
    return name;
}

// 0x4C19B0
void ConfigSetting::readFromStream(std::istream& is)
{
    if (std::holds_alternative<int32_t>(value)) {
        int v = 0;
        is >> v;
        value = int32_t(v);
    } else if (std::holds_alternative<std::string>(value)) {
        value = config_readEscaped(is);
    } else if (std::holds_alternative<bool>(value)) {
        bool b = false;
        is >> std::boolalpha >> b;
        value = b;
    }
    registry->save(*this);
}

// 0x4C1B60
std::string ConfigSetting::toString() const
{
    if (const std::string* s = std::get_if<std::string>(&value))
        return *s;
    std::ostringstream os;
    config_writeAny(value, os);
    return os.str();
}

// 0x4C1C50
void ConfigSetting::fromString(const std::string& s)
{
    if (std::holds_alternative<std::string>(value)) {
        value = s;
        registry->save(*this);
    } else {
        std::istringstream is(s);
        readFromStream(is);
    }
}

void ConfigSetting::set(ConfigValue v)
{
    value = std::move(v);
    registry->save(*this);
}

// 0x45A0F0
std::string settingToString(const ConfigSetting& s)
{
    std::ostringstream os;
    config_writeAny(s.value, os);
    if (os.fail())
        throw std::bad_cast();
    return os.str();
}

// ---------------------------------------------------------------------------
// ConfigRegistry (MED's RegistrySettingsStore)

// 0x4C2300
ConfigRegistry::~ConfigRegistry() = default;

// 0x4C28A0
void ConfigRegistry::attach(const MEDRegistryKey& key)
{
    key_ = std::make_unique<MEDRegistryKey>(key);
    for (ConfigSetting* s : settings_)
        load(*s);
}

// 0x4C2A00
void ConfigRegistry::registerSetting(ConfigSetting* s)
{
    if (key_)
        load(*s);
    settings_.push_back(s);
}

// 0x4C26C0. A string value replaces the setting's value whatever it held
// (boost::any took the new type); a dword becomes a bool only when the
// setting holds a bool.
void ConfigRegistry::load(ConfigSetting& s)
{
    if (!key_ || !key_->queryValue(s.name))
        return;
    RegValueClass cls = key_->getValueType();
    if (cls == RegValueClass::String) {
        s.value = key_->getString();
    } else if (cls == RegValueClass::Dword) {
        if (std::holds_alternative<bool>(s.value))
            s.value = key_->getDword() != 0;
        else
            s.value = int32_t(key_->getDword());
    }
}

// 0x4C23B0 (MED dereferenced the key unchecked: a setting saved before
// attach crashed; the port does nothing then.)
void ConfigRegistry::save(const ConfigSetting& s)
{
    if (!key_)
        return;
    if (const int32_t* i = std::get_if<int32_t>(&s.value))
        key_->setDword(s.name, uint32_t(*i));
    else if (const std::string* str = std::get_if<std::string>(&s.value))
        key_->setString(s.name, *str);
    else if (const bool* b = std::get_if<bool>(&s.value))
        key_->setDword(s.name, *b ? 1u : 0u);
}

// 0x4C2070
void ConfigRegistry::deleteValue(const ConfigSetting& s)
{
    if (key_)
        key_->deleteValue(s.name);
}

// ---------------------------------------------------------------------------
// The five settings (0xB556B0, 0xB557D0, 0xB55880, 0xB55920, 0xB55C00; their
// atexit destructors 0xB56220.. are the C++ static destructors).

ConfigSetting g_cfgExclusiveSoundOutput(
    &ConfigRegistry::instance(), "ExclusiveSoundOutput",
    "If you want sound from all other programs but MED to be suppressed when playing, set this to 'true'", true);
ConfigSetting g_cfgShowBalloonHelp(
    &ConfigRegistry::instance(), "ShowBalloonHelp",
    "If you want to suppress the popup help messages, then set this to 'false', program must be restarted for this to take effect",
    true);
ConfigSetting g_cfgOutputPlugin(&ConfigRegistry::instance(), "OutputPlugin", "The name of the WinAmp output plugin",
                                std::string());
ConfigSetting g_cfgPluginDir(&ConfigRegistry::instance(), "PluginDir", "The location of the WinAmp plugins",
                             std::string("<unset>"));
ConfigSetting g_cfgSampleUndoCount(
    &ConfigRegistry::instance(), "SampleUndoCount",
    "Maximum number of undos permitted in Sample Editor. Can be adjusted to optimize memory usage", int32_t(5));

// ---------------------------------------------------------------------------
// Text helpers

// 0x4C1500. A backslash comes out as three: MED's switch case wrote "\\\\"
// and fell through into the default put of the character itself.
void config_writeEscaped(std::ostream& os, const std::string& s)
{
    for (char c : s) {
        switch (c) {
        case '\t':
            os << "\\t";
            break;
        case '\n':
        case '\r':
            os << "\\n";
            break;
        case ' ':
            os << "\\s";
            break;
        case '\\':
            os << "\\\\";
            os.put(c);
            break;
        default:
            os.put(c);
            break;
        }
    }
}

// 0x4C1720. MED's loop never read past its first character (no get() in
// the loop: it wrote that character forever); the port reads on to the end
// of the stream with MED's escapes: \n and \r -> LF, \s -> space, \t ->
// TAB, and \\ -> two backslashes (MED's case fell into the default put).
std::string config_readEscaped(std::istream& is)
{
    std::ostringstream os;
    bool escaped = false;
    is >> std::ws;
    for (int c = is.get(); c != std::char_traits<char>::eof(); c = is.get()) {
        if (!escaped) {
            if (c == '\\')
                escaped = true;
            else
                os.put(char(c));
            continue;
        }
        escaped = false;
        switch (c) {
        case '\\':
            os.put('\\');
            os.put(char(c));
            break;
        case 'n':
        case 'r':
            os.put('\n');
            break;
        case 's':
            os.put(' ');
            break;
        case 't':
            os.put('\t');
            break;
        default:
            os.put(char(c));
            break;
        }
    }
    return os.str();
}

// 0x4C1880 (the variant holds nothing else, so MED's "<No known conversion
// for a <type>" branch cannot happen).
void config_writeAny(const ConfigValue& v, std::ostream& os)
{
    if (const int32_t* i = std::get_if<int32_t>(&v)) {
        os << long(*i);
    } else if (const std::string* s = std::get_if<std::string>(&v)) {
        config_writeEscaped(os, *s);
    } else if (const bool* b = std::get_if<bool>(&v)) {
        os.setf(std::ios_base::boolalpha);
        os << *b;
    }
}

} // namespace med
