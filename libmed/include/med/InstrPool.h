// The instrument pool catalogue (IPool.cpp, 0x420740..0x42B290): the
// directories the user added to the pool window, each with its instrument
// files and the per-file settings applied when one is loaded by name
// (instruments of a song that were saved by name only, or the pool
// window's double click). InstrPool sits at g_app+23812
// (AppState::instrPool). The pool window itself (IPoolWin, ui.instr) is
// the program's.
//
// The catalogue is kept in "Instruments.txt" (current directory), text
// with CRLF line ends (MED wrote it through a text-mode std::ofstream):
//
//   #OctaMED Instrument List
//   #SaveDate <GetDateFormat short date>
//   #SaveTime <GetTimeFormat time>
//   #Directory <path>
//   "<file name>" LS:<n> LL:<n> NL PP TR:<c> FT:<c> VO:<c>
//   ...
//   #End
//
// Writer 0x428B60 and reader 0x42AC00 are not Hex-Rays functions; both
// were ported from the disassembly across their Armadillo nanomites (each
// int3 there is a replaced jcc / jmp, decoded by its length and context).
// Entry fields, all optional: LS loop start and LL loop length (written
// when non-zero, LL also sets the loop flag), NL when there is a loop
// length but the loop is off (flags & 3 == 0), PP when loop and ping-pong
// are both on (flags & 3 == 3), TR transpose and FT finetune (when non-zero)
// and VO volume (when not 127). MED wrote TR / FT / VO with
// operator<<(char): the raw byte, not a number, while the reader parses
// "XX:<decimal>" tokens (parseKeyToken 0x41F990), so those three never
// survive a save / load. Kept as MED does it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace med {

class Song;
class IPoolDir;

// 52 bytes.
class IPoolEntry {
public:
    // 0x422B10
    IPoolEntry() = default;
    // 0x424B00
    explicit IPoolEntry(const std::string& fileName);
    // 0x423960 copy / 0x424B60 operator= / 0x422B40 destructor: implicit.

    // 0x424BF0: name "", every field 0, volume 127.
    void clear();
    // 0x424A20 (symbols.json: IPoolDir::setName; it assigns the string at
    // +4, which is this class's name)
    void setName(const std::string& n) { name = n; }

    // 0x424C30 (loc_, not a Hex-Rays function; InstrPool::loadByName's
    // body): loads the file into `song`'s instrument `instr`
    // (Song::loadInstrumentFile with keepParams); unless keepParams, then
    // applies loop (LS / LL, loop flag), volume, transpose, finetune and
    // the ping-pong flag. Nothing without a song.
    void load(Song* song, int instr, bool keepParams) const;

    enum Flags : uint8_t {
        FlagLoop = 0x01,      // loop on (LL sets it, NL clears bits 0-1)
        FlagPingPong = 0x02,  // "PP" (with FlagLoop)
        FlagDeleted = 0x04,   // purgeDeleted drops these
    };

    // +0: the owning directory, set by IPoolDir::insertEntrySorted. The
    // first 32 bytes are an IPoolEntryRef {dir, name}: 0x424C30 calls
    // IPoolEntryRef::fullPath on the entry itself.
    IPoolDir* dir = nullptr;     // +0
    std::string name;            // +4  file name (no directory)
    uint8_t flags = 0;           // +32 Flags
    int32_t loopStart = 0;       // +36 "LS:" (Song::setSampleLoop start)
    int32_t loopLength = 0;      // +40 "LL:"
    uint8_t volume = 127;        // +44 "VO:" (Instrument::setVolume)
    int8_t transpose = 0;        // +45 "TR:" -128..127 (Instrument::setTranspose)
    int8_t fineTune = 0;         // +46 "FT:" -8..7 (Instrument::setFineTune)
    uint8_t unk47 = 0;           // +47 copied, cleared, never read
    uint16_t unk48 = 0;          // +48 copied, cleared, never read
};

// 52 bytes: the entries of one directory, sorted by name (case-sensitive
// memcmp order).
class IPoolDir {
public:
    // 0x428280: trailing backslash stripped (setPath).
    explicit IPoolDir(const std::string& path);
    // 0x428390 copy / 0x4296B0 operator= / 0x428410 destructor: implicit.

    // 0x420740: nullptr when out of range.
    IPoolEntry* entryAt(int idx);
    // 0x4208B0: -1 if `e` is not one of this directory's entries.
    int indexOf(const IPoolEntry* e) const;
    // 0x421710: the directory path.
    const std::string& name() const { return path; }
    // 0x421740: strcmp on the names; nullptr if none.
    IPoolEntry* findEntryByName(const std::string& fileName);
    // 0x424A80: path + "\\" + file (MED's separator; the port joins with
    // std::filesystem::path, whose separator is the platform's).
    std::string makeFilePath(const std::string& file) const;
    // 0x424D80: assigns, strips one trailing backslash (the port also
    // strips a trailing '/').
    void setPath(const std::string& p);
    // 0x428320
    void removeEntry(int index);
    // 0x4293D0: inserts before the first entry whose name compares >= e's;
    // an entry with the same name is overwritten. Returns the index.
    int insertEntrySorted(const IPoolEntry& e);
    // 0x429960: if the name differs: copy, erase, reinsert sorted.
    // Returns the entry's new index. MED never assigns `newName` (the copy
    // goes back in with its old name); kept.
    unsigned renameEntry(unsigned idx, const std::string& newName);
    // 0x429AB0: drops the entries with FlagDeleted.
    void purgeDeleted();

    std::vector<IPoolEntry> entries;  // +0
    std::string path;                 // +24 no trailing backslash
};

// {directory, file name}: what the pool window hands around.
struct IPoolEntryRef {
    IPoolDir* dir = nullptr;
    std::string name;
    // 0x424BC0: dir->makeFilePath(name)
    std::string fullPath() const;
};

// 24 bytes.
class InstrPool {
public:
    // 0x42B290: loadIndex("Instruments.txt", false); any exception is
    // swallowed (catch(...)).
    InstrPool();

    // 0x421800: first directory (in path order) holding the file.
    IPoolEntry* findEntryByName(const std::string& fileName);
    // 0x424E30: finds the file over all directories and loads it into
    // `song`'s instrument `instr` with the entry's settings (IPoolEntry::load).
    // When missing: unless `quiet`, timed status message string 523.
    // `quiet` is also IPoolEntry::load's keepParams (the song loader
    // passes true: the song keeps its own instrument settings).
    // Returns true on failure (also when song is nullptr), as MED did.
    bool loadByName(Song* song, int instr, const std::string& fileName, bool quiet);
    // 0x42A1B0
    void removeDir(int index);
    // 0x42A6E0: keeps dirs sorted by path; returns the index.
    int insertDirSorted(const IPoolDir& d);
    // 0x42A8D0 (cdecl, on app().instrPool): enumerates path\*.* into a
    // new IPoolDir, inserts it sorted, then notifies the pool window
    // (MED: WindowList::sendToId(4, 0x8100) and (4, 0x8102, 0, index);
    // host().notifyWindow in the port). Returns the index.
    int addDirectory(const std::string& path);
    // 0x42AC00 (not a Hex-Rays function): reads the catalogue (format in
    // the file comment). Without `merge` the directories are cleared when
    // the "#OCTAMED" header is seen. Then notifies the pool window (4,
    // 0x8103). Throws OM_Error_File(loadStr(516), path) when the header is
    // missing, also when the file cannot be read.
    void loadIndex(const std::string& path, bool merge);
    // 0x428B60 (not a Hex-Rays function): writes the catalogue.
    void saveIndex(const std::string& path) const;

    // Port: points every entry's `dir` at the IPoolDir holding it. MED's
    // entries kept the address of the IPoolDir they were inserted into,
    // which insertDirSorted's copy and any reallocation of `dirs` left
    // dangling; the port relinks after each change of `dirs`.
    void relinkEntries();

    std::vector<IPoolDir> dirs;  // +0  sorted by path
};

} // namespace med
