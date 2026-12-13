// MEDRegistryKey (0x4BB940..0x4BDE70, medregistry.cpp): MED's wrapper over
// a Windows registry key, 80 bytes, vftable B61390 (only the destructor).
//
// libmed has no registry. A key is a path in RegistryStore, a key/value
// store kept in a settings file beside the program (docs/PORTING.md
// "Registry / MED.cfg"). The paths, value names and value types are MED's,
// so the same settings land under the same names:
//   HKEY_CURRENT_USER/Software/RBF Software/MED SoundStudio <ver>   (g_app+264)
//     LanguageDLL                      REG_SZ   (cmd_setLanguage*)
//     Settings/<ConfigSetting name>    REG_DWORD / REG_SZ (ConfigRegistry)
//     SavedPaths/<key>                 REG_SZ   (SavedPaths)
//     MRU_<n>/"1".."10"                REG_SZ   (mru_*)
//
// MED threw RegException where the Win32 call failed; the port keeps that
// for the reads of a value that does not exist (the only throws callers can
// see), and keeps lastError with Win32's numbers (0 ERROR_SUCCESS,
// 2 ERROR_FILE_NOT_FOUND, 259 ERROR_NO_MORE_ITEMS) for the rest.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

namespace med {

// Win32 REG_* value types, as stored (MEDRegistryKey+60).
enum class RegType : uint32_t {
    None = 0,
    Sz = 1,
    ExpandSz = 2,
    Binary = 3,
    Dword = 4,
    DwordBigEndian = 5,
    Link = 6,
    MultiSz = 7,
};

// MED's value classes (getValueType, table g_regTypeToClass B612DC:
// {2,0,0,2,1,1,2,3,2,2,2}, anything >= 12 -> Binary).
enum class RegValueClass : int32_t {
    String = 0,       // REG_SZ, REG_EXPAND_SZ
    Dword = 1,        // REG_DWORD, REG_DWORD_BIG_ENDIAN
    Binary = 2,       // everything else
    MultiString = 3,  // REG_MULTI_SZ
};

// The predefined root keys a path's first component names
// (rootKeyFromName 0x4BBE10: "HKEY_CLASSES_ROOT" .. "HKEY_DYN_DATA").
enum class RegRoot : int32_t {
    None = 0,
    ClassesRoot,
    CurrentUser,
    LocalMachine,
    Users,
    PerformanceData,
    CurrentConfig,
    DynData,
};

// A key path split into components ("HKEY_CURRENT_USER/Software/..."; the
// separators are '/' and '\\', table off_D5B034). MED kept it as a
// std::vector<std::string> at MEDRegistryKey+4.
class RegPath {
public:
    RegPath() = default;
    // 0x4BDD80
    explicit RegPath(const std::string& path);

    // 0x4BD950: appends the components of `path` to `out`.
    static void split(std::vector<std::string>& out, const std::string& path);
    // 0x4BC9F0: components joined with '/', the last `dropLast` left out.
    std::string join(unsigned dropLast) const;
    // 0x4BCB20: join(1)
    std::string parentPath() const;
    // 0x4BCB40: join(0)
    std::string fullPath() const;

    std::vector<std::string> parts;
};

// One stored value.
struct RegValue {
    RegType type = RegType::None;
    std::vector<uint8_t> data;   // raw bytes as Win32 kept them (REG_SZ with its NUL)
};

// The settings file: every key MED's code opens, by full path
// (case-insensitive like the registry), and its values. Loaded once at
// startup and written back by save() (the app calls it on exit and after
// settings dialogs). Port-only class, not in MED.exe.
//
// File format (text, UTF-8, LF): one "[<full key path>]" line per key,
// then "<value name> = <type>:<data>" lines, type one of sz, expand_sz,
// dword (0x%08X), dword_be, multi_sz (values separated by '|'), hex
// (bytes), hex(<n>) (other REG_ types); control characters, space, '\\',
// '=', '|', '[' and ']' in names and strings written as \xHH. '#' and ';'
// lines are comments.
class RegistryStore {
public:
    static RegistryStore& instance();

    bool load(const std::filesystem::path& file);
    bool save() const;
    bool save(const std::filesystem::path& file) const;
    const std::filesystem::path& file() const { return file_; }

    bool keyExists(const std::string& path) const;
    void createKey(const std::string& path);
    // Deletes the key and everything below it.
    bool deleteKey(const std::string& path);
    std::vector<std::string> subKeys(const std::string& path) const;

    const RegValue* value(const std::string& path, const std::string& name) const;
    void setValue(const std::string& path, const std::string& name, RegValue v);
    bool deleteValue(const std::string& path, const std::string& name);

    // MED took no lock; ConfigSettings may be saved from the audio thread.
    std::recursive_mutex& mutex() const { return lock_; }

private:
    struct Key {
        std::map<std::string, RegValue> values;   // value name, lower case -> value
        std::map<std::string, std::string> names; // lower case -> name as written
    };
    std::filesystem::path file_;
    std::map<std::string, Key> keys_;             // full path, lower case
    std::map<std::string, std::string> keyNames_; // lower case -> path as written
    mutable std::recursive_mutex lock_;
};

class MEDRegistryKey {
public:
    // Thrown by the value readers when no value is cached (0x4BCDF0).
    class RegException {
    public:
        // 0x4BCDF0
        RegException(const std::string& msg, const MEDRegistryKey* key);
        // 0x4BD040 copy / 0x4BCFF0 destructor: implicit.

        int32_t lastError = 0;  // +0  key's lastError
        std::string keyPath;    // +4
        std::string message;    // +32
    };

    // 0x4BDDE0: parses "HKEY_xxx/a/b/c" and opens it from the root key.
    explicit MEDRegistryKey(const std::string& fullPath);
    // 0x4BDAD0: parent's path + subPath's components, opened (not created).
    MEDRegistryKey(const MEDRegistryKey& parent, const std::string& subPath);
    // 0x4BCEE0: copies the path, reopens.
    MEDRegistryKey(const MEDRegistryKey& other);
    // 0x4BD640: copies the path, reopens.
    MEDRegistryKey& operator=(const MEDRegistryKey& other);
    // vtbl+0: 0x4BCEC0 scalar deleting destructor -> 0x4BCD50.
    virtual ~MEDRegistryKey();

    // 0x4BB940 getHKey: MED returned the HKEY; every caller only tests it.
    bool isOpen() const { return open_; }
    // 0x4BB950
    int32_t getLastError() const { return lastError_; }
    // 0x4BCD00
    std::string getPath() const;

    // 0x4BBC80: opens the key (path components from firstComponent on;
    // KEY_READ for the intermediate ones, KEY_ALL_ACCESS for the last).
    // Sets lastError 2 when it does not exist.
    void openPath(RegRoot root, unsigned firstComponent);
    // 0x4BBE10
    RegRoot rootKeyFromName() const;
    // 0x4BC200: creates every missing component; true on success.
    bool create();

    // 0x4BC3C0: reads the value into the cache (+32 name, +60 type,
    // +64 size, +72 data); false if it does not exist.
    bool queryValue(const std::string& valueName);
    // 0x4BC4C0: clears the cache if it holds this value; returns the
    // Win32 error (0 = deleted).
    int32_t deleteValue(const std::string& valueName);
    // 0x4BC6E0: creates the key if needed, REG_SZ.
    bool setString(const std::string& name, const std::string& value);
    // 0x4BC7C0: REG_MULTI_SZ.
    bool setMultiString(const std::string& name, const std::vector<std::string>& values);
    // 0x4BC9A0: REG_DWORD.
    bool setDword(const std::string& name, uint32_t value);

    // Readers of the cached value (after queryValue). Each throws
    // RegException when no value is cached.
    // 0x4BCF70: (1 << type) & g_regTypeClassMasks[typeClass]
    //           ({0x86, 0x30, -1, 0x80}).
    bool valueIsType(RegValueClass typeClass) const;
    // 0x4BD0D0
    RegValueClass getValueType() const;
    // 0x4BD140
    RegType getSystemValueType() const;
    // 0x4BD190: REG_SZ copy; REG_EXPAND_SZ with %VAR% expanded
    // (ExpandEnvironmentStrings); REG_MULTI_SZ joined with spaces; throws
    // for other types.
    std::string getString() const;
    // 0x4616E0: queryValue + getString; "" when missing or not a string.
    std::string getString(const std::string& valueName);
    // 0x4BD320: copies min(size, maxLen) bytes; returns the count.
    int32_t getBinary(void* dst, int32_t maxLen) const;
    // 0x4BD390
    uint32_t getSize() const;
    // 0x4BD3E0: REG_DWORD, or REG_DWORD_BIG_ENDIAN byte-swapped; throws
    // for other types.
    uint32_t getDword() const;
    // 0x4BD810: splits a REG_MULTI_SZ.
    void getMultiString(std::vector<std::string>& out) const;

    // 0x4BD6B0: names of the subkeys; throws RegException on errors other
    // than ERROR_NO_MORE_ITEMS.
    void enumSubkeys(std::vector<std::string>& out);
    // 0x4BDB90: deletes every subkey of `parent`'s key recursively, then
    // this key; throws RegException on failure.
    void deleteTree(const MEDRegistryKey& parent);
    // 0x4BDE70: opens the parent path's key and deleteTree(parent).
    void deleteKey();

private:
    RegPath path_;                 // +4  (vector<std::string>)
    bool open_ = false;            // +28 HKEY
    std::string valueName_;        // +32 cached value's name ("" = none)
    RegType valueType_ = RegType::None;  // +60
    uint32_t valueSize_ = 0;       // +64
    // +68 capacity / +72 buffer of the cached value
    std::vector<uint8_t> valueData_;
    int32_t lastError_ = 0;        // +76 Win32 LONG
};

} // namespace med
