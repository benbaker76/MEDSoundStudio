// MEDRegistryKey (medregistry.cpp, 0x4BB940..0x4BDE70) over RegistryStore,
// the port's settings file in place of the Windows registry.
#include "med/MEDRegistryKey.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace med {

namespace {

std::string lowerAscii(const std::string& s)
{
    std::string r = s;
    for (char& c : r) {
        if (c >= 'A' && c <= 'Z')
            c = char(c + 32);
    }
    return r;
}

// The settings file's escaping: control characters, space, '\\', '=',
// '|', '[' and ']' as \xHH, so a line splits at its blanks.
std::string escapeText(const std::string& s)
{
    std::string r;
    for (unsigned char c : s) {
        if (c <= ' ' || c == '\\' || c == '=' || c == '|' || c == '[' || c == ']' || c == 0x7F) {
            char buf[5];
            std::snprintf(buf, sizeof buf, "\\x%02X", c);
            r += buf;
        } else {
            r += char(c);
        }
    }
    return r;
}

int hexDigit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

std::string unescapeText(const std::string& s)
{
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 3 < s.size() + 0 && s[i + 1] == 'x') {
            int h = hexDigit(s[i + 2]), l = hexDigit(s[i + 3]);
            if (h >= 0 && l >= 0) {
                r += char(h * 16 + l);
                i += 3;
                continue;
            }
        }
        r += s[i];
    }
    return r;
}

struct TypeName {
    RegType type;
    const char* name;
};
[[maybe_unused]] constexpr std::array<TypeName, 6> kTypeNames = {{
    {RegType::Sz, "sz"},
    {RegType::ExpandSz, "expand_sz"},
    {RegType::MultiSz, "multi_sz"},
    {RegType::Dword, "dword"},
    {RegType::DwordBigEndian, "dword_be"},
    {RegType::Binary, "hex"},
}};

std::string encodeValue(const RegValue& v)
{
    const auto& d = v.data;
    auto cstr = [&](size_t from) {
        size_t end = from;
        while (end < d.size() && d[end] != 0)
            ++end;
        return std::string(reinterpret_cast<const char*>(d.data()) + from, end - from);
    };
    char buf[32];
    switch (v.type) {
    case RegType::Sz:
        return "sz:" + escapeText(cstr(0));
    case RegType::ExpandSz:
        return "expand_sz:" + escapeText(cstr(0));
    case RegType::MultiSz: {
        std::string r = "multi_sz:";
        size_t pos = 0;
        bool first = true;
        while (pos < d.size()) {
            std::string part = cstr(pos);
            if (!first)
                r += '|';
            r += escapeText(part);
            first = false;
            pos += part.size() + 1;
        }
        return r;
    }
    case RegType::Dword:
    case RegType::DwordBigEndian:
        if (d.size() == 4) {
            uint32_t x = uint32_t(d[0]) | uint32_t(d[1]) << 8 | uint32_t(d[2]) << 16 | uint32_t(d[3]) << 24;
            std::snprintf(buf, sizeof buf, "0x%08X", x);
            return std::string(v.type == RegType::Dword ? "dword:" : "dword_be:") + buf;
        }
        break;
    default:
        break;
    }
    std::string r;
    if (v.type == RegType::Binary) {
        r = "hex:";
    } else {
        std::snprintf(buf, sizeof buf, "hex(%u):", unsigned(v.type));
        r = buf;
    }
    for (uint8_t b : d) {
        std::snprintf(buf, sizeof buf, "%02X", b);
        r += buf;
    }
    return r;
}

bool decodeValue(const std::string& text, RegValue& v)
{
    size_t colon = text.find(':');
    if (colon == std::string::npos)
        return false;
    std::string tname = text.substr(0, colon);
    std::string body = text.substr(colon + 1);
    v.data.clear();
    auto putStr = [&](const std::string& s) {
        v.data.insert(v.data.end(), s.begin(), s.end());
        v.data.push_back(0);
    };
    if (tname == "sz" || tname == "expand_sz") {
        v.type = tname == "sz" ? RegType::Sz : RegType::ExpandSz;
        putStr(unescapeText(body));
        return true;
    }
    if (tname == "multi_sz") {
        v.type = RegType::MultiSz;
        size_t start = 0;
        if (body.empty())
            return true;
        for (;;) {
            size_t bar = body.find('|', start);
            putStr(unescapeText(body.substr(start, bar == std::string::npos ? std::string::npos : bar - start)));
            if (bar == std::string::npos)
                break;
            start = bar + 1;
        }
        return true;
    }
    if (tname == "dword" || tname == "dword_be") {
        v.type = tname == "dword" ? RegType::Dword : RegType::DwordBigEndian;
        uint32_t x = uint32_t(std::strtoul(body.c_str(), nullptr, 0));
        v.data = {uint8_t(x), uint8_t(x >> 8), uint8_t(x >> 16), uint8_t(x >> 24)};
        return true;
    }
    if (tname == "hex") {
        v.type = RegType::Binary;
    } else if (tname.rfind("hex(", 0) == 0) {
        v.type = RegType(std::strtoul(tname.c_str() + 4, nullptr, 10));
    } else {
        return false;
    }
    for (size_t i = 0; i + 1 < body.size(); i += 2) {
        int h = hexDigit(body[i]), l = hexDigit(body[i + 1]);
        if (h < 0 || l < 0)
            return false;
        v.data.push_back(uint8_t(h * 16 + l));
    }
    return true;
}

// The parent path of a full key path ("" for a root).
std::string parentOf(const std::string& path)
{
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

// Win32 error numbers MEDRegistryKey keeps in lastError.
constexpr int32_t ErrorFileNotFound = 2;

} // namespace

// ---------------------------------------------------------------------------
// RegistryStore

RegistryStore& RegistryStore::instance()
{
    // Never destroyed: it stands in for the Windows registry, which outlived
    // every MED object. Singletons that save their settings while being
    // destroyed at exit (FXEngine -> VSTPluginProvider::saveSettings) still
    // find it there.
    static RegistryStore* store = new RegistryStore;
    return *store;
}

bool RegistryStore::load(const std::filesystem::path& file)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    file_ = file;
    keys_.clear();
    keyNames_.clear();
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return false;
    std::string line, cur;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';')
            continue;
        if (line[0] == '[') {
            size_t end = line.rfind(']');
            cur = unescapeText(line.substr(1, end == std::string::npos ? std::string::npos : end - 1));
            createKey(cur);
            continue;
        }
        if (cur.empty())
            continue;
        size_t eq = line.find(" = ");
        if (eq == std::string::npos)
            continue;
        RegValue v;
        if (decodeValue(line.substr(eq + 3), v))
            setValue(cur, unescapeText(line.substr(0, eq)), std::move(v));
    }
    return true;
}

bool RegistryStore::save() const
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    if (file_.empty())
        return false;
    return save(file_);
}

bool RegistryStore::save(const std::filesystem::path& file) const
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    out << "# MED SoundStudio settings (the Windows registry keys MED.exe used)\n";
    for (const auto& [lower, key] : keys_) {
        auto nameIt = keyNames_.find(lower);
        out << '[' << escapeText(nameIt != keyNames_.end() ? nameIt->second : lower) << "]\n";
        for (const auto& [vlower, value] : key.values) {
            auto n = key.names.find(vlower);
            out << escapeText(n != key.names.end() ? n->second : vlower) << " = " << encodeValue(value) << '\n';
        }
    }
    return bool(out);
}

bool RegistryStore::keyExists(const std::string& path) const
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    return keys_.count(lowerAscii(path)) != 0;
}

void RegistryStore::createKey(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    std::string p = path;
    while (!p.empty()) {
        std::string l = lowerAscii(p);
        if (keys_.count(l))
            break;
        keys_[l];
        keyNames_[l] = p;
        p = parentOf(p);
    }
}

bool RegistryStore::deleteKey(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    std::string l = lowerAscii(path);
    if (!keys_.count(l))
        return false;
    std::string prefix = l + "/";
    for (auto it = keys_.begin(); it != keys_.end();) {
        if (it->first == l || it->first.compare(0, prefix.size(), prefix) == 0) {
            keyNames_.erase(it->first);
            it = keys_.erase(it);
        } else {
            ++it;
        }
    }
    return true;
}

std::vector<std::string> RegistryStore::subKeys(const std::string& path) const
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    std::vector<std::string> out;
    std::string prefix = lowerAscii(path) + "/";
    for (const auto& [lower, key] : keys_) {
        if (lower.size() > prefix.size() && lower.compare(0, prefix.size(), prefix) == 0 &&
            lower.find('/', prefix.size()) == std::string::npos) {
            const std::string& name = keyNames_.at(lower);
            out.push_back(name.substr(prefix.size()));
        }
    }
    return out;
}

const RegValue* RegistryStore::value(const std::string& path, const std::string& name) const
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    auto k = keys_.find(lowerAscii(path));
    if (k == keys_.end())
        return nullptr;
    auto v = k->second.values.find(lowerAscii(name));
    return v == k->second.values.end() ? nullptr : &v->second;
}

void RegistryStore::setValue(const std::string& path, const std::string& name, RegValue v)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    createKey(path);
    Key& k = keys_[lowerAscii(path)];
    std::string l = lowerAscii(name);
    k.values[l] = std::move(v);
    k.names[l] = name;
}

bool RegistryStore::deleteValue(const std::string& path, const std::string& name)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    auto k = keys_.find(lowerAscii(path));
    if (k == keys_.end())
        return false;
    std::string l = lowerAscii(name);
    k->second.names.erase(l);
    return k->second.values.erase(l) != 0;
}

// ---------------------------------------------------------------------------
// RegPath

// 0x4BDD80
RegPath::RegPath(const std::string& path)
{
    split(parts, path);
}

// 0x4BD950: separators '\\' and '/' (g_regPathSeparators D5B034); empty
// components are kept.
void RegPath::split(std::vector<std::string>& out, const std::string& path)
{
    std::string rest = path;
    for (size_t i = rest.find_first_of("\\/"); i != std::string::npos; i = rest.find_first_of("\\/")) {
        out.push_back(rest.substr(0, i));
        rest = rest.substr(i + 1);
    }
    out.push_back(rest);
}

// 0x4BC9F0. (MED's loop ran past the end through vector::at's
// out_of_range when dropLast > size; the port joins nothing then.)
std::string RegPath::join(unsigned dropLast) const
{
    std::string r;
    if (parts.size() == dropLast || dropLast > parts.size())
        return r;
    for (size_t i = 0; i < parts.size() - dropLast; ++i) {
        if (i)
            r.append(1, '/');
        r += parts.at(i);
    }
    return r;
}

// 0x4BCB20
std::string RegPath::parentPath() const
{
    return join(1);
}

// 0x4BCB40
std::string RegPath::fullPath() const
{
    return join(0);
}

// ---------------------------------------------------------------------------
// MEDRegistryKey

// 0x4BCDF0
MEDRegistryKey::RegException::RegException(const std::string& msg, const MEDRegistryKey* key)
    : message(msg)
{
    if (key) {
        keyPath = key->getPath();
        lastError = key->lastError_;
    }
}

// 0x4BDDE0
MEDRegistryKey::MEDRegistryKey(const std::string& fullPath)
    : path_(fullPath)
{
    openPath(rootKeyFromName(), 1);
}

// 0x4BDAD0: opened relative to the parent's HKEY: nothing opens when the
// parent is not open.
MEDRegistryKey::MEDRegistryKey(const MEDRegistryKey& parent, const std::string& subPath)
    : path_(parent.path_)
{
    unsigned first = unsigned(path_.parts.size());
    RegPath::split(path_.parts, subPath);
    openPath(parent.open_ ? parent.rootKeyFromName() : RegRoot::None, first);
}

// 0x4BCEE0
MEDRegistryKey::MEDRegistryKey(const MEDRegistryKey& other)
    : path_(other.path_)
{
    openPath(rootKeyFromName(), 1);
}

// 0x4BD640
MEDRegistryKey& MEDRegistryKey::operator=(const MEDRegistryKey& other)
{
    if (this != &other) {
        open_ = false;
        valueData_.clear();
        valueName_.clear();
        valueType_ = RegType::None;
        valueSize_ = 0;
        lastError_ = 0;
        path_ = other.path_;
        openPath(rootKeyFromName(), 1);
    }
    return *this;
}

// 0x4BCD50 (and the scalar deleting destructor 0x4BCEC0)
MEDRegistryKey::~MEDRegistryKey() = default;

// 0x4BCD00
std::string MEDRegistryKey::getPath() const
{
    return path_.fullPath();
}

// 0x4BBC80: MED opened the components one by one from `root` (the parent's
// HKEY for a sub-key); the store keeps every key by its full path.
void MEDRegistryKey::openPath(RegRoot root, unsigned firstComponent)
{
    open_ = false;
    if (root == RegRoot::None)
        return;
    if (firstComponent >= path_.parts.size()) {
        open_ = true;  // nothing left to open: the root (parent) itself
        return;
    }
    if (RegistryStore::instance().keyExists(getPath()))
        open_ = true;
    else
        lastError_ = ErrorFileNotFound;
}

// 0x4BBE10: the first component compared exactly (std::string::compare).
RegRoot MEDRegistryKey::rootKeyFromName() const
{
    if (path_.parts.empty())
        return RegRoot::None;
    const std::string& r = path_.parts[0];
    if (r == "HKEY_CLASSES_ROOT")
        return RegRoot::ClassesRoot;
    if (r == "HKEY_CURRENT_USER")
        return RegRoot::CurrentUser;
    if (r == "HKEY_LOCAL_MACHINE")
        return RegRoot::LocalMachine;
    if (r == "HKEY_USERS")
        return RegRoot::Users;
    if (r == "HKEY_PERFORMANCE_DATA")
        return RegRoot::PerformanceData;
    if (r == "HKEY_CURRENT_CONFIG")
        return RegRoot::CurrentConfig;
    if (r == "HKEY_DYN_DATA")
        return RegRoot::DynData;
    return RegRoot::None;
}

// 0x4BC200: RegCreateKeyEx for every component after the root.
bool MEDRegistryKey::create()
{
    if (open_)
        return true;
    if (rootKeyFromName() == RegRoot::None)
        return false;
    if (path_.parts.size() > 1)
        RegistryStore::instance().createKey(getPath());
    open_ = true;
    return true;
}

// 0x4BC3C0
bool MEDRegistryKey::queryValue(const std::string& valueName)
{
    valueName_.clear();
    if (!open_)
        return false;
    RegistryStore& store = RegistryStore::instance();
    std::lock_guard<std::recursive_mutex> g(store.mutex());
    const RegValue* v = store.value(getPath(), valueName);
    if (!v) {
        lastError_ = ErrorFileNotFound;
        return false;
    }
    if (valueData_.size() < v->data.size())
        valueData_.resize(v->data.size());
    std::copy(v->data.begin(), v->data.end(), valueData_.begin());
    valueType_ = v->type;
    valueSize_ = uint32_t(v->data.size());
    valueName_ = valueName;
    return true;
}

// 0x4BC4C0: returns 0 when the key is not open (MED returned its null HKEY).
int32_t MEDRegistryKey::deleteValue(const std::string& valueName)
{
    if (valueName_ == valueName)
        valueName_.clear();
    if (!open_)
        return 0;
    return RegistryStore::instance().deleteValue(getPath(), valueName) ? 0 : ErrorFileNotFound;
}

// 0x4BC6E0
bool MEDRegistryKey::setString(const std::string& name, const std::string& value)
{
    if (!open_ && !create())
        return false;
    RegValue v;
    v.type = RegType::Sz;
    v.data.assign(value.begin(), value.end());
    v.data.push_back(0);
    RegistryStore::instance().setValue(getPath(), name, std::move(v));
    return true;
}

// 0x4BC7C0: the strings each with its NUL, and no extra terminating NUL
// (MED sized the buffer as the sum of length + 1).
bool MEDRegistryKey::setMultiString(const std::string& name, const std::vector<std::string>& values)
{
    if (!open_ && !create())
        return false;
    RegValue v;
    v.type = RegType::MultiSz;
    for (const std::string& s : values) {
        v.data.insert(v.data.end(), s.begin(), s.end());
        v.data.push_back(0);
    }
    RegistryStore::instance().setValue(getPath(), name, std::move(v));
    return true;
}

// 0x4BC9A0
bool MEDRegistryKey::setDword(const std::string& name, uint32_t value)
{
    if (!open_ && !create())
        return false;
    RegValue v;
    v.type = RegType::Dword;
    v.data = {uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24)};
    RegistryStore::instance().setValue(getPath(), name, std::move(v));
    return true;
}

// 0x4BCF70: g_regTypeClassMasks B612CC.
bool MEDRegistryKey::valueIsType(RegValueClass typeClass) const
{
    static constexpr uint32_t masks[4] = {0x86, 0x30, 0xFFFFFFFF, 0x80};
    if (!open_ || valueName_.empty())
        throw RegException("Key doesn't exist", this);
    uint32_t t = uint32_t(valueType_);
    uint32_t bit = t >= 0x20 ? 1u : 1u << t;  // MED: type >= 32 shifts by 0
    return (bit & masks[size_t(typeClass)]) != 0;
}

// 0x4BD0D0: g_regTypeToClass B612DC has 11 entries; MED read the dword
// after the table for type 11 (REG_QWORD): Binary here.
RegValueClass MEDRegistryKey::getValueType() const
{
    static constexpr int32_t classes[11] = {2, 0, 0, 2, 1, 1, 2, 3, 2, 2, 2};
    if (!open_ || valueName_.empty())
        throw RegException("getting type for value which doesn't exist", this);
    uint32_t t = uint32_t(valueType_);
    if (t >= 11)
        return RegValueClass::Binary;
    return RegValueClass(classes[t]);
}

// 0x4BD140
RegType MEDRegistryKey::getSystemValueType() const
{
    if (!open_ || valueName_.empty())
        throw RegException("getting system type for value which doesn't exist", this);
    return valueType_;
}

// 0x4BD190. A REG_MULTI_SZ value throws as well: MED joined the strings
// (their first characters only, separated by spaces) and then fell into
// the throw; the joined text was never returned.
std::string MEDRegistryKey::getString() const
{
    if (!open_ || valueName_.empty())
        throw RegException("getting value which doesn't exist", this);
    auto cstr = [&]() {
        size_t n = 0;
        while (n < valueSize_ && valueData_[n] != 0)
            ++n;
        return std::string(reinterpret_cast<const char*>(valueData_.data()), n);
    };
    if (valueType_ == RegType::Sz)
        return cstr();
    if (valueType_ != RegType::ExpandSz)
        throw RegException("Trying to get a string representation of a non-string value", this);
    // ExpandEnvironmentStrings into 1000 bytes: %VAR% replaced, unknown
    // names left as they are.
    std::string src = cstr();
    std::string r;
    for (size_t i = 0; i < src.size(); ++i) {
        if (src[i] == '%') {
            size_t end = src.find('%', i + 1);
            if (end != std::string::npos) {
                std::string var = src.substr(i + 1, end - i - 1);
                const char* val = var.empty() ? nullptr : std::getenv(var.c_str());
                if (val) {
                    r += val;
                    i = end;
                    continue;
                }
            }
        }
        r += src[i];
    }
    if (r.size() >= 1000)
        return src;  // the expansion did not fit: MED kept the unexpanded text
    return r;
}

// 0x4616E0
std::string MEDRegistryKey::getString(const std::string& valueName)
{
    if (!queryValue(valueName) || getValueType() != RegValueClass::String)
        return std::string();
    return getString();
}

// 0x4BD320
int32_t MEDRegistryKey::getBinary(void* dst, int32_t maxLen) const
{
    if (!open_ || valueName_.empty())
        throw RegException("Trying to get value which doesn't exist", this);
    int32_t n = int32_t(valueSize_);
    if (maxLen < n)
        n = maxLen;
    if (n > 0)
        std::memcpy(dst, valueData_.data(), size_t(n));
    return n;
}

// 0x4BD390
uint32_t MEDRegistryKey::getSize() const
{
    if (!open_ || valueName_.empty())
        throw RegException("Trying to get size of value which doesn't exist", this);
    return valueSize_;
}

// 0x4BD3E0
uint32_t MEDRegistryKey::getDword() const
{
    if (!open_ || valueName_.empty())
        throw RegException("Trying to get value which doesn't exist", this);
    uint8_t b[4] = {};
    std::memcpy(b, valueData_.data(), std::min<size_t>(4, valueData_.size()));
    uint32_t x = uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
    if (valueType_ == RegType::Dword)
        return x;
    if (valueType_ != RegType::DwordBigEndian)
        throw RegException("Trying to get integer representation of non-integer value ", this);
    return (x >> 24) | ((x >> 8) & 0xFF00) | ((x << 8) & 0xFF0000) | (x << 24);
}

// 0x4BD810
void MEDRegistryKey::getMultiString(std::vector<std::string>& out) const
{
    if (!open_ || valueName_.empty())
        throw RegException("Trying to get value which doesn't exist", this);
    if (valueType_ != RegType::MultiSz)
        return;
    size_t pos = 0;
    while (pos < valueSize_ && valueData_[pos] != 0) {
        size_t end = pos;
        while (end < valueSize_ && valueData_[end] != 0)
            ++end;
        out.emplace_back(reinterpret_cast<const char*>(valueData_.data()) + pos, end - pos);
        pos = end + 1;
    }
}

// 0x4BD6B0
void MEDRegistryKey::enumSubkeys(std::vector<std::string>& out)
{
    if (!open_)
        return;
    for (std::string& name : RegistryStore::instance().subKeys(getPath()))
        out.push_back(std::move(name));
}

// 0x4BDB90: every subkey's tree first, then this key (RegDeleteKey on the
// parent's handle with the last component).
void MEDRegistryKey::deleteTree(const MEDRegistryKey& parent)
{
    if (!open_ || !parent.open_)
        return;
    std::vector<std::string> subs;
    enumSubkeys(subs);
    for (const std::string& name : subs) {
        MEDRegistryKey sub(*this, name);
        sub.deleteTree(*this);
    }
    open_ = false;
    if (!RegistryStore::instance().deleteKey(getPath())) {
        lastError_ = ErrorFileNotFound;
        throw RegException("", this);
    }
}

// 0x4BDE70
void MEDRegistryKey::deleteKey()
{
    MEDRegistryKey parent(path_.parentPath());
    deleteTree(parent);
}

} // namespace med
