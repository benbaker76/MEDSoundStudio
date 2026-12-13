// Loading an MMD0..MMD3 module into a Song (MED's MmdLoad.cpp,
// 0x46B750..0x46ED40). SongLoader::loadSongFile (0x46ED40, io.formats)
// detects the id and calls loadMMD; the .vstfx sidecar is read there
// afterwards (med/VstFxSidecar.h).
#pragma once

#include <cstdint>

namespace med {

class MFile;   // io.formats (med/MFile.h)
class Song;

class MmdLoader {
public:
    // 0x46C6E0. `f` is positioned anywhere (the loader seeks to 0);
    // `mmdId` is the file's id, only its low byte '0'..'3' matters
    // (< '2': MMD0song, == '0': 3-byte MMD0 cells). Appends one SubSong per
    // module in the multi-module chain (MMD0::extraSongs of the FIRST
    // header counts them; samples come from the first header's smplarr),
    // fills instruments, samples (MmdSampleHeader / synth / HighLife /
    // VSTi), play sequences, sections, blocks, MMD0exp data and mix-group /
    // track tag lists; instruments without data are looked up in the
    // instrument pool by name (InstrPool::loadByName, warning 524). Then
    // ScanSongConvertToMixMode (no MIX flag), ScanSongConvertTempo
    // (8-channel) and the per-block ScanConvertOldVolToNew.
    //
    // MED's HWND parent (UpdateWindow calls) and the status-bar message
    // (strings 300 / 306) are gone; the collected warnings, which MED showed
    // at the end with OM_Error_Multi::report, go to host().messageBox as one
    // OM_Error_Multi message. Errors are thrown (OM_Error_File, OM_EOF,
    // OM_Error_Misc string 242).
    static void loadMMD(MFile& f, Song& song, uint32_t mmdId);
};

} // namespace med
