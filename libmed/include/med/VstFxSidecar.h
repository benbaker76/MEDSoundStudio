// The `<song file>.vstfx` sidecar: the state chunks of the VST effect
// plugins in every mix group (FX group), which the MMD format has no place
// for. MED wrote it at the end of MmdSaver::saveMMD3 (0x4A08F0, as a
// std::list<std::list<VstFxChunk>>) and read it at the end of
// SongLoader::loadSongFile (0x46ED40, io.formats), after any song format.
//
// Layout, all ids big-endian uint32:
//   'VSTX'
//   per mix group, sub-song by sub-song (only the saved sub-songs), group by
//   group:  'FXGR'  { 'DATA' uint32 length, length bytes }*
//   'ENDF'
// A group's chunks are its FXEngine's plugin instances in order (FXPlugin
// getChunk, vtable +60, taken under the FXEngine lock +102520).
//
// Reading (loadSongFile): the first id must be 'VSTX' (else OM_Error_File
// with string 239); then if the next id is 'FXGR', for each sub-song of the
// loaded song and each of its mix groups, ids are read until: 'DATA' ->
// a plugin is created from the chunk in that group's FXEngine
// (PluginHost::addInstance 0x46C490), 'FXGR' -> next group, 'ENDF' -> stop
// everything. Groups the file has no data for keep no plugins.
//
// When no group has any plugin the saver writes nothing and removes a
// stale sidecar (MED: Qt QFile::remove at 0xA6E23B).
//
// read() takes the whole file up to 'ENDF'; MED stopped reading as soon as
// the song had no more mix groups, so a file holding more groups than the
// song (or lacking 'ENDF' after them) behaves the same in apply() but
// read() consumes, or fails on, the rest.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace med {

class MFile;   // io.formats (med/MFile.h)
class Song;

struct VstFxSidecar {
    static constexpr uint32_t kIdVstx = 0x56535458;   // 'VSTX'
    static constexpr uint32_t kIdFxgr = 0x46584752;   // 'FXGR'
    static constexpr uint32_t kIdData = 0x44415441;   // 'DATA'
    static constexpr uint32_t kIdEndf = 0x454E4446;   // 'ENDF'

    // One plugin's state chunk (MED's VstFxChunk: a std::vector<char>).
    using Chunk = std::vector<char>;
    // One mix group's chunks (MED's VstFxChunkGroup: std::list<VstFxChunk>).
    using Group = std::vector<Chunk>;

    // In file order: sub-song-major, mix-group-minor.
    std::vector<Group> groups;
    // MED's "write the sidecar" flag (saveMMD3's local at ebp-0x29): set
    // by collect() when any mix group's plugin list is non-empty, even if
    // every slot in it is null (then the file holds only empty groups).
    bool anyPlugins = false;

    // `songPath` + ".vstfx".
    static std::string pathFor(const std::string& songPath);

    // True if the sidecar is to be written: anyPlugins, or (after read())
    // any group holds a chunk.
    bool hasChunks() const;

    // Part of 0x4A08F0: the chunks of every plugin of every mix group of the
    // sub-songs being saved (all of them, or only Song::curSubSong).
    static VstFxSidecar collect(Song& song, bool allSubSongs);

    // Part of 0x4A08F0: VSTX, FXGR/DATA..., ENDF.
    void write(MFile& f) const;

    // Part of 0x46ED40: reads the file as loadSongFile did. Throws
    // OM_Error_File (string 239, `fileName`) when the id is not 'VSTX'.
    void read(MFile& f, const std::string& fileName);

    // Part of 0x46ED40: hands the chunks to the song's mix groups' FX
    // engines in the order read() consumed them (sub-songs of `song` x
    // their mix groups, stopping where the file ended).
    void apply(Song& song) const;
};

} // namespace med
