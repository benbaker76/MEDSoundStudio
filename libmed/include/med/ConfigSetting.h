// Named settings (typeutil / settings.cpp, 0x4C0EF0..0x4C2A00): MED's
// second option system, beside the numeric MED.cfg options of med/Config.h.
// Only five settings use it (static initializers 0xB556B0..0xB55C00):
//
//   ExclusiveSoundOutput  bool        true       (sound output)
//   ShowBalloonHelp       bool        true       (read by 0x450480)
//   OutputPlugin          std::string ""         (WinAmp output plugin name)
//   PluginDir             std::string "<unset>"  (WinAmp plugin dir, 0x459CC0)
//   SampleUndoCount       int         5          (sample editor, 0x497600)
//
// Each is stored by name under the app key's "Settings" subkey (REG_DWORD
// for int and bool, REG_SZ for strings): RegistryStore in the port. MED
// held boost::any values; here std::variant<bool, int32_t, std::string>,
// whose alternative is fixed by the default (as boost::any's held type was).
#pragma once

#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace med {

class MEDRegistryKey;
class ConfigRegistry;

using ConfigValue = std::variant<bool, int32_t, std::string>;

// 68 bytes in MED.exe.
class ConfigSetting {
public:
    // 0x432460: value and default from defVal, registers itself with
    // `registry` (ConfigRegistry::registerSetting), which loads the stored
    // value right away if the registry's key is attached.
    ConfigSetting(ConfigRegistry* registry, const std::string& name,
                  const std::string& description, ConfigValue defVal);
    // 0x4323B0 (the atexit_cfg_* stubs 0xB56220.. call it).
    ~ConfigSetting();
    ConfigSetting(const ConfigSetting&) = delete;
    ConfigSetting& operator=(const ConfigSetting&) = delete;

    // 0x4580C0: value = default, then the registry deletes the stored value.
    void resetToDefault();
    // 0x459320 (conf low: reads this+56, inside the name string; checked
    // against callers when ported).
    std::string getName() const;
    // 0x4C19B0: parses a value of the current type from `is` (int,
    // config_readEscaped string, bool with boolalpha) and saves it.
    void readFromStream(std::istream& is);
    // 0x4C1B60: strings as they are, int / bool through config_writeAny.
    std::string toString() const;
    // 0x4C1C50: strings assigned and saved; others parsed by readFromStream.
    void fromString(const std::string& s);

    // Port: typed access (MED's readers did boost::any_cast<T>(value),
    // throwing bad_any_cast on a mismatch; std::get throws the same way).
    bool getBool() const { return std::get<bool>(value); }
    int32_t getInt() const { return std::get<int32_t>(value); }
    const std::string& getString() const { return std::get<std::string>(value); }
    // Port: assign and save (MED assigned the any then called
    // ConfigRegistry::save).
    void set(ConfigValue v);

    ConfigValue value;                     // +0  boost::any*
    ConfigValue defaultValue;              // +4  boost::any*
    std::string description;               // +8
    std::string name;                      // +36 registry value name
    ConfigRegistry* registry = nullptr;    // +64
};

// 0x45A0F0 settingToString: config_writeAny into an ostringstream; throws
// std::bad_cast if the stream failed.
std::string settingToString(const ConfigSetting& s);

// MED's RegistrySettingsStore, 28 bytes, the function-local static of
// instance() (DC9D60). OctaMEDApp's constructor attaches the app key's
// "Settings" subkey.
class ConfigRegistry {
public:
    // 0x4B6EA0 (classified util; declared here).
    static ConfigRegistry& instance();
    ConfigRegistry() = default;
    // 0x4C2300 (atexit 0xB564C0)
    ~ConfigRegistry();
    ConfigRegistry(const ConfigRegistry&) = delete;
    ConfigRegistry& operator=(const ConfigRegistry&) = delete;

    // 0x4C28A0: keeps a copy of `key` and loads every registered setting.
    void attach(const MEDRegistryKey& key);
    // 0x4C2A00: loads the setting now if a key is attached, then keeps it.
    void registerSetting(ConfigSetting* s);
    // 0x4C26C0: if the value exists: string class -> std::string; dword
    // class -> bool when the setting holds a bool (value != 0), else int.
    void load(ConfigSetting& s);
    // 0x4C23B0: int / bool as REG_DWORD, std::string as REG_SZ.
    void save(const ConfigSetting& s);
    // 0x4C2070
    void deleteValue(const ConfigSetting& s);

    const std::vector<ConfigSetting*>& settings() const { return settings_; }

private:
    std::unique_ptr<MEDRegistryKey> key_;   // +0
    std::vector<ConfigSetting*> settings_;  // +4 (not owned)
};

// The five settings (globals; the init_cfg_* static initializers
// 0xB556B0, 0xB557D0, 0xB55880, 0xB55920, 0xB55C00 construct them).
extern ConfigSetting g_cfgExclusiveSoundOutput;  // DC0978
extern ConfigSetting g_cfgShowBalloonHelp;       // DC1398
extern ConfigSetting g_cfgOutputPlugin;          // DC1908
extern ConfigSetting g_cfgPluginDir;             // DC1950
extern ConfigSetting g_cfgSampleUndoCount;       // DC8838

// Text helpers of the settings serialisation.
// 0x4C1500: escapes TAB as "\t", CR / LF as "\n", space as "\s"; a '\'
// comes out as three backslashes (MED's switch fell through).
void config_writeEscaped(std::ostream& os, const std::string& s);
// 0x4C1720: skips leading white space, reads to the end of the stream,
// unescaping \n \r \s \t (\\ gives two backslashes). MED's loop never
// advanced past the first character; see the .cpp.
std::string config_readEscaped(std::istream& is);
// 0x4C1880: int as decimal, std::string escaped, bool with boolalpha;
// MED wrote "<No known conversion for a <type>" for anything else.
void config_writeAny(const ConfigValue& v, std::ostream& os);

} // namespace med
