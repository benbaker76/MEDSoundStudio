// The instrument pool catalogue (IPool.cpp, 0x420740..0x42B290; the
// methods are classified ui.instr, the class is io.config's).
#include "med/InstrPool.h"

#include "med/AppState.h"
#include "med/Config.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/Sample.h"
#include "med/Song.h"

#include "Config/AsciiUtil.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace med {

namespace {

// The pool window's id in MED's window list (WindowPosEntry "Instrument
// Pool") and the messages the catalogue sends it.
constexpr int PoolWindowId = 4;
constexpr uint32_t PoolMsgRefresh = 0x8100;
constexpr uint32_t PoolMsgSelectDir = 0x8102;
constexpr uint32_t PoolMsgReloaded = 0x8103;

} // namespace

// ---------------------------------------------------------------------------
// IPoolEntry

// 0x424B00
IPoolEntry::IPoolEntry(const std::string& fileName)
    : name(fileName)
{
}

// 0x424BF0
void IPoolEntry::clear()
{
    name.clear();
    flags = 0;
    loopLength = 0;
    loopStart = 0;
    fineTune = 0;
    transpose = 0;
    unk47 = 0;
    volume = 127;
    unk48 = 0;
}

// 0x424C30 (loc_, from the disassembly; two of its jcc are nanomites:
// the instrument range test is read as instr < 63, unsigned).
void IPoolEntry::load(Song* song, int instr, bool keepParams) const
{
    if (!song)
        return;
    IPoolEntryRef ref{dir, name};
    song->loadInstrumentFile(unsigned(instr), dir ? ref.fullPath() : name, keepParams);
    if (keepParams)
        return;
    if (unsigned(instr) >= unsigned(MaxInstruments))
        return;
    Instrument& in = song->instruments[size_t(instr)];
    song->setSampleLoop(unsigned(instr), loopStart, loopLength, (flags & FlagLoop) != 0);
    in.setVolume(volume);
    in.setTranspose(int16_t(transpose));
    in.setFineTune(int16_t(fineTune));
    if (Sample* s = in.sample()) {
        bool pingPong = (flags >> 1) & 1;
        s->detach();
        s->data->setPingPong(pingPong);
    }
}

// ---------------------------------------------------------------------------
// IPoolDir

// 0x428280
IPoolDir::IPoolDir(const std::string& p)
{
    setPath(p);
}

// 0x420740
IPoolEntry* IPoolDir::entryAt(int idx)
{
    if (idx < 0 || size_t(idx) >= entries.size())
        return nullptr;
    return &entries[size_t(idx)];
}

// 0x4208B0
int IPoolDir::indexOf(const IPoolEntry* e) const
{
    for (size_t i = 0; i < entries.size(); ++i) {
        if (&entries[i] == e)
            return int(i);
    }
    return -1;
}

// 0x421740
IPoolEntry* IPoolDir::findEntryByName(const std::string& fileName)
{
    for (IPoolEntry& e : entries) {
        if (std::strcmp(e.name.c_str(), fileName.c_str()) == 0)
            return &e;
    }
    return nullptr;
}

// 0x424A80
std::string IPoolDir::makeFilePath(const std::string& file) const
{
    return (std::filesystem::path(path) / file).string();
}

// 0x424D80
void IPoolDir::setPath(const std::string& p)
{
    path = p;
    if (!path.empty() && (path.back() == '\\' || path.back() == '/'))
        path.erase(path.size() - 1);
}

// 0x428320
void IPoolDir::removeEntry(int index)
{
    entries.erase(entries.begin() + index);
}

// 0x4293D0: memcmp over the shorter length, then the lengths: the order of
// std::string::compare.
int IPoolDir::insertEntrySorted(const IPoolEntry& e)
{
    const std::string key = e.name;
    size_t i = 0;
    for (; i < entries.size(); ++i) {
        int c = key.compare(entries[i].name);
        if (c == 0) {
            entries[i] = e;
            entries[i].dir = this;
            return int(i);
        }
        if (c < 0)
            break;
    }
    auto it = entries.insert(entries.begin() + std::ptrdiff_t(i), e);
    it->dir = this;
    return int(i);
}

// 0x429960
unsigned IPoolDir::renameEntry(unsigned idx, const std::string& newName)
{
    if (std::strcmp(entries.at(idx).name.c_str(), newName.c_str()) == 0)
        return idx;
    IPoolEntry copy = entries[idx];
    entries.erase(entries.begin() + std::ptrdiff_t(idx));
    return unsigned(insertEntrySorted(copy));
}

// 0x429AB0
void IPoolDir::purgeDeleted()
{
    std::vector<IPoolEntry> kept;
    for (const IPoolEntry& e : entries) {
        if ((e.flags & IPoolEntry::FlagDeleted) == 0)
            kept.push_back(e);
    }
    entries = kept;
}

// 0x424BC0
std::string IPoolEntryRef::fullPath() const
{
    return dir->makeFilePath(name);
}

// ---------------------------------------------------------------------------
// InstrPool

// 0x42B290
InstrPool::InstrPool()
{
    try {
        loadIndex("Instruments.txt", false);
    } catch (...) {
    }
}

void InstrPool::relinkEntries()
{
    for (IPoolDir& d : dirs) {
        for (IPoolEntry& e : d.entries)
            e.dir = &d;
    }
}

// 0x421800
IPoolEntry* InstrPool::findEntryByName(const std::string& fileName)
{
    for (IPoolDir& d : dirs) {
        if (IPoolEntry* e = d.findEntryByName(fileName))
            return e;
    }
    return nullptr;
}

// 0x424E30
bool InstrPool::loadByName(Song* song, int instr, const std::string& fileName, bool quiet)
{
    if (!song)
        return true;
    IPoolEntry* e = findEntryByName(fileName);
    if (!e) {
        if (!quiet)
            host().showStatusTimed(loadStr(523));
        return true;
    }
    e->load(song, instr, quiet);
    return false;
}

// 0x42A1B0
void InstrPool::removeDir(int index)
{
    dirs.erase(dirs.begin() + index);
    relinkEntries();
}

// 0x42A6E0: after the directories that compare <= d's path.
int InstrPool::insertDirSorted(const IPoolDir& d)
{
    size_t i = 0;
    for (; i < dirs.size(); ++i) {
        if (d.path.compare(dirs[i].path) < 0)
            break;
    }
    dirs.insert(dirs.begin() + std::ptrdiff_t(i), d);
    relinkEntries();
    return int(i);
}

// 0x42A8D0 (the FindFirstFile loop is garbled in Hex-Rays; from the
// disassembly: every entry of "<path>\*.*" that is not a directory becomes
// an IPoolEntry; a failing FindFirstFile gives an empty directory).
int InstrPool::addDirectory(const std::string& path)
{
    IPoolDir d(path);
    std::error_code ec;
    for (std::filesystem::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ec2;
        if (it->is_directory(ec2))
            continue;
        d.insertEntrySorted(IPoolEntry(it->path().filename().string()));
    }
    int index = insertDirSorted(d);
    host().notifyWindow(PoolWindowId, PoolMsgRefresh, 0, 0);
    host().notifyWindow(PoolWindowId, PoolMsgSelectDir, 0, index);
    return index;
}

// 0x42AC00 (not a Hex-Rays function; from the disassembly). MED read the
// file with a text-mode std::ifstream and getline(buf, 300): CRs are
// dropped here, and a line of 300 characters or more stops the reading
// (the stream's failbit), as it did.
void InstrPool::loadIndex(const std::string& path, bool merge)
{
    std::ifstream in(path, std::ios::binary);
    bool found = false;
    int cur = -1;
    std::string line;
    while (in && std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.size() >= 300)
            break;
        const char* buf = line.c_str();
        if (buf[0] == '#') {
            if (ascii::strnicmp(buf, "#END", 4) == 0)
                break;
            if (ascii::strnicmp(buf, "#OCTAMED", 8) == 0 && !found) {
                found = true;
                if (!merge)
                    dirs.clear();
                continue;
            }
            if (!found || ascii::strnicmp(buf, "#DIRECTORY ", 11) != 0)
                continue;
            const char* dirPath = buf + 11;
            bool known = false;
            for (const IPoolDir& d : dirs) {
                if (ascii::stricmp(d.path.c_str(), dirPath) == 0) {
                    known = true;
                    break;
                }
            }
            // A directory already listed leaves the current one as it was
            // (MED's jump skips the store of the index).
            if (!known)
                cur = insertDirSorted(IPoolDir(dirPath));
            continue;
        }
        if (!found || cur == -1)
            continue;
        IPoolDir& dir = dirs[size_t(cur)];

        // The file name: quoted (to the next '"') or bare (to the next
        // blank), at most 80 characters.
        const char* p = buf;
        bool quoted = *p == '"';
        if (quoted)
            ++p;
        char term = quoted ? '"' : ' ';
        char nameBuf[81];
        char* q = nameBuf;
        while (*p != term && *p != 0 && q < nameBuf + 80)
            *q++ = *p++;
        *q = 0;
        if (*p == '"')
            ++p;

        IPoolEntry e;
        e.setName(nameBuf);
        while (*p == ' ')
            ++p;
        if (*p) {
            int32_t val = 0;
            for (uint16_t code; (code = parseKeyToken(&p, &val)) != 0;) {
                switch (code) {
                case 0x4C53:  // LS
                    e.loopStart = val;
                    break;
                case 0x4C4C:  // LL
                    e.flags |= IPoolEntry::FlagLoop;
                    e.loopLength = val;
                    break;
                case 0x4E4C:  // NL
                    e.flags &= 0xFC;
                    break;
                case 0x5050:  // PP
                    e.flags |= IPoolEntry::FlagPingPong;
                    break;
                case 0x4654:  // FT
                    e.fineTune = int8_t(val > 7 ? 7 : val < -8 ? -8 : val);
                    break;
                case 0x5452:  // TR
                    e.transpose = int8_t(val > 127 ? 127 : val < -128 ? -128 : val);
                    break;
                case 0x564F:  // VO
                    e.volume = uint8_t(val > 127 ? 127 : val < 0 ? 0 : val);
                    break;
                default:
                    break;
                }
            }
        }
        dir.insertEntrySorted(e);
    }
    host().notifyWindow(PoolWindowId, PoolMsgReloaded, 0, 0);
    if (!found)
        throw OM_Error_File(loadStr(516), path);
}

// 0x428B60 (not a Hex-Rays function; from the disassembly). The '\n's of
// MED's text-mode std::ofstream are written as CRLF.
void InstrPool::saveIndex(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        return;
    out << "#OctaMED Instrument List" << "\r\n";
    // GetLocalTime + GetDateFormatA / GetTimeFormatA with the user's
    // defaults; the port writes the en-US defaults (M/d/yyyy, h:mm:ss tt).
    std::time_t now = std::time(nullptr);
    std::tm lt{};
#if defined(_WIN32)
    localtime_s(&lt, &now);
#else
    localtime_r(&now, &lt);
#endif
    char date[180], time[180];
    std::snprintf(date, sizeof date, "%d/%d/%d", lt.tm_mon + 1, lt.tm_mday, lt.tm_year + 1900);
    int hour12 = lt.tm_hour % 12 == 0 ? 12 : lt.tm_hour % 12;
    std::snprintf(time, sizeof time, "%d:%02d:%02d %s", hour12, lt.tm_min, lt.tm_sec, lt.tm_hour < 12 ? "AM" : "PM");
    out << "#SaveDate " << date << "\r\n";
    out << "#SaveTime " << time << "\r\n";

    for (const IPoolDir& d : dirs) {
        out << "#Directory " << d.path << "\r\n";
        for (const IPoolEntry& e : d.entries) {
            // An entry without a name is skipped (the jump at 0x428E66
            // is a nanomite; its target is taken to be the next entry).
            if (e.name.empty())
                continue;
            out << '"' << e.name << '"';
            if (e.loopStart != 0)
                out << " LS:" << e.loopStart;
            if (e.loopLength != 0) {
                out << " LL:" << e.loopLength;
                unsigned m = e.flags & 3;
                if (m == 0)
                    out << " NL";
                else if (m == 3)
                    out << " PP";
            }
            // operator<<(ostream&, char): the raw byte (see the header).
            if (e.transpose != 0)
                out << " TR:" << char(e.transpose);
            if (e.fineTune != 0)
                out << " FT:" << char(e.fineTune);
            if (e.volume != 127)
                out << " VO:" << char(e.volume);
            out << "\r\n";
        }
    }
    out << "#End" << "\r\n";
}

} // namespace med
