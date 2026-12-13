// The numeric option set and MED.cfg (config.cpp, 0x487810..0x487F00).
#include "med/Config.h"

#include "med/AppState.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/Paths.h"
#include "med/ProgKeys.h"
#include "med/StringUtil.h"

#include "Config/AsciiUtil.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace med {

namespace {

// g_configTables (DC86B8): the head of the registration list.
ConfigTable* g_configTables = nullptr;

} // namespace

// 0x487810
ConfigTable::ConfigTable(ConfigEntry* entries_)
    : next(nullptr), entries(entries_)
{
    if (g_configTables) {
        ConfigTable* t = g_configTables;
        while (t->next)
            t = t->next;
        t->next = this;
    } else {
        g_configTables = this;
    }
}

ConfigTable* Config::tables()
{
    return g_configTables;
}

void Config::registerSchema()
{
    // MED's 31 ConfigTable objects were statics of the modules that owned
    // the options; their constructors ran from the static initializers in
    // this order.
    static std::vector<std::unique_ptr<ConfigTable>> nodes;
    if (!nodes.empty())
        return;
    for (ConfigEntry* entries : configSchemaTables())
        nodes.push_back(std::make_unique<ConfigTable>(entries));
}

// 0x487850
ConfigEntry* Config::findById(int32_t id)
{
    for (ConfigTable* t = g_configTables; t; t = t->next) {
        for (ConfigEntry* e = t->entries; e->id != 0; ++e) {
            if (e->id == id)
                return e;
        }
    }
    return nullptr;
}

// 0x487890: lstrcmp (case-sensitive).
ConfigEntry* Config::findByName(const char* name)
{
    for (ConfigTable* t = g_configTables; t; t = t->next) {
        for (ConfigEntry* e = t->entries; e->id != 0; ++e) {
            if (std::strcmp(e->name, name) == 0)
                return e;
        }
    }
    return nullptr;
}

// 0x4878E0
int32_t Config::idFromName(const char* name)
{
    ConfigEntry* e = findByName(name);
    return e ? e->id : 0;
}

// 0x487A10
ConfigEntry* Config::setValue(int32_t id, int32_t value, bool quiet)
{
    ConfigEntry* e = findById(id);
    if (!e)
        return nullptr;
    int32_t v = value;
    if (e->min != e->max) {
        if (value < e->min)
            v = e->min;
        else if (value > e->max)
            v = e->max;
    }
    e->value = v;
    if (e->ctrlId && !quiet)
        host().refreshControl(e->ctrlId);
    return e;
}

// 0x487930 (loc_, from the disassembly).
void Config::set(int32_t id, int32_t value, bool quiet)
{
    ConfigEntry* e = findById(id);
    if (!e)
        return;
    int32_t v = value;
    if (e->min != e->max) {
        if (v < e->min)
            v = e->min;
        else if (v > e->max)
            v = e->max;
    }
    if (e->onChange) {
        int32_t old = e->value;
        e->value = v;
        try {
            e->onChange(e);
        } catch (const OptFuncInvalidValue&) {
            e->value = old;
        }
    } else {
        e->value = v;
    }
    if (e->ctrlId && !quiet)
        host().refreshControl(e->ctrlId);
}

// 0x487A70
int32_t Config::getValue(int32_t id)
{
    ConfigEntry* e = findById(id);
    return e ? e->value : 0;
}

// 0x487A90
bool Config::isEnabled(int32_t id)
{
    ConfigEntry* e = findById(id);
    return e && e->value != 0;
}

// 0x487AB0
void Config::toggle(int32_t id)
{
    ConfigEntry* e = findById(id);
    int32_t v = e ? e->value : 0;
    set(id, v == 0, false);
}

// 0x487AE0
void Config::applyAll()
{
    for (ConfigTable* t = g_configTables; t; t = t->next) {
        for (ConfigEntry* e = t->entries; e->id != 0; ++e) {
            if (e->onChange)
                e->onChange(e);
        }
    }
}

// 0x487BD0
void Config::apply(int32_t id)
{
    ConfigEntry* e = findById(id);
    if (e && e->onChange)
        e->onChange(e);
}

// 0x487CA0
void Config::loadFile(const std::string& path)
{
    MFile f(path, false);
    bool inSection = false;
    if (f.readBE32() == 0x4F4D4B31) {  // 'OMK1': a ProgKeys.cfg
        if (app().progKeys)
            app().progKeys->load(path);
        host().refreshControl(1394);
        return;
    }
    f.seek(0);

    // MED's line buffer: 299 characters (CRs are dropped, not counted); a
    // longer line continues as the next one.
    constexpr size_t LineMax = 299;
    constexpr size_t NameMax = 280;
    char line[LineMax + 1];
    char name[NameMax + 1];
    for (;;) {
        size_t n = 0;
        try {
            for (;;) {
                uint8_t c = f.readU8();
                if (c == '\n' || n >= LineMax)
                    break;
                if (c != '\r')
                    line[n++] = char(c);
            }
        } catch (const OM_EOF&) {
            break;  // catch at 0x487EB3: the end of the file ends the loop
        }
        line[n] = 0;

        if (line[0] == '#') {
            if (ascii::strnicmp(line + 1, "END", 3) == 0)
                break;
            if (ascii::strnicmp(line + 1, "OCTAMED_OPTIONS", 15) == 0 && !inSection)
                inSection = true;
            continue;
        }
        if (!inSection)
            continue;

        const char* p = line;
        char* q = name;
        while (*p != '=' && *p != 0) {
            *q++ = *p++;
            if (q >= name + NameMax)
                break;
        }
        char* last = q - 1;
        while (last > name && (*last == ' ' || *last == '\t'))
            --last;
        last[1] = 0;
        if (*p == 0)
            continue;

        ConfigEntry* e = findByName(name);
        if (!e)
            continue;
        do {
            ++p;
        } while (*p == ' ' || *p == '\t');

        if (e->handler) {
            char* v = const_cast<char*>(p);
            if (*v == '"' && (e->flags & ConfigLines) == 0) {
                ++v;
                char* end = v;
                while (*end && *end != '"' && *end != '\r' && *end != '\n')
                    ++end;
                *end = 0;
            }
            e->handler(v, &f);
        } else {
            set(e->id, parseIntDecOrHex(p), false);
        }
    }
    if (!inSection)
        throw OM_Error_File(loadStr(244), path);
}

// 0x487F00 (not a Hex-Rays function; ported from the disassembly).
void Config::saveFile(const std::string& path)
{
    MFile f(path, true, false, true);
    f.writeString("#OctaMED_options\r\n");
    for (ConfigTable* t = g_configTables; t; t = t->next) {
        for (ConfigEntry* e = t->entries; e->id != 0; ++e) {
            if (e->flags & ConfigNoSave)
                continue;
            if ((e->flags & ConfigLines) == 0)
                f.writeString(e->name);
            if (e->handler) {
                if (e->flags & ConfigLines) {
                    e->handler(nullptr, &f);
                } else {
                    f.writeString(" = ");
                    e->handler(nullptr, &f);
                    f.writeString("\r\n");
                }
            } else {
                char buf[100];
                if (e->min < 0)
                    std::snprintf(buf, sizeof buf, " = %ld\r\n", long(e->value));
                else
                    std::snprintf(buf, sizeof buf, " = 0x%lX\r\n", static_cast<unsigned long>(uint32_t(e->value)));
                f.writeString(buf);
            }
        }
    }
    f.writeString("#End\r\n");
}

// 0x44B3B0 cmd_saveDefaultConfig
void Config::saveDefault()
{
    saveFile((getExecutableDir() / "MED.cfg").string());
}

// 0x490930 getConfiguredMixRate
int32_t Config::getMixRateHz()
{
    switch (getValue(cfg::PlaybackFrequency)) {
    case 0:
        return 11025;
    case 1:
        return 22050;
    case 2:
        return 44100;
    case 3:
        return 48000;
    default:
        return 1;
    }
}

bool Config::setOnChange(int32_t id, ConfigOnChange fn)
{
    ConfigEntry* e = findById(id);
    if (!e)
        return false;
    e->onChange = fn;
    return true;
}

bool Config::setHandler(const char* name, ConfigHandler fn)
{
    ConfigEntry* e = findByName(name);
    if (!e)
        return false;
    e->handler = fn;
    return true;
}

bool Config::setCtrlId(int32_t id, int32_t ctrlId)
{
    ConfigEntry* e = findById(id);
    if (!e)
        return false;
    e->ctrlId = ctrlId;
    return true;
}

} // namespace med
