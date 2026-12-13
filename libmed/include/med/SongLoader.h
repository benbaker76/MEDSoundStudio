// Loading a song file of any format MED reads (File / Open): format
// detection by magic and dispatch to the loaders, then the companion
// <file>.vstfx (VST effect setup) when present.
#pragma once

#include <memory>
#include <string>

namespace med {

class Song;

class SongLoader {
public:
    // 0x46ED40 (MED: Song* loadSongFile(HWND parent, const char* path); the
    // HWND went to MmdLoader / ModLoader for progress and message boxes,
    // which go through the host here).
    //
    // Allocates a Song and dispatches on the first long (big-endian):
    //   'PP20','PX20','XPKF','SFCD','SFHD' (packed)  OM_Error_File(234)
    //   "MMD" + byte > '3' (MMD4+)     OM_Error_File(238)
    //   'MMD0'..'MMD3'                 MmdLoader::loadMMD (io.mmd)
    //   'MThd'                         SmfLoader::load
    //   'MED\2' / 'MED\3' / 'MED\4'    OM_Error_File(235 / 236 / 237)
    //   'IMPM'                         ItLoader::load
    //   'Exte' + "nded module: "       XmLoader::load (memcmp of 13 bytes)
    //   long at 1080: 'M.K.','FLT4','M!K!' ModLoader::load 4 channels;
    //            'OCTA' 8; '1CHN'..'9CHN' 1..9 (a further "..CH" test is
    //            hidden by Armadillo nanomites at 0x46EF..: see notes)
    //   long at 44 'SCRM' and BE16 at 28 == 0x1A10  S3mLoader::load
    //   otherwise                      OM_Error_File(239)
    // then setCurrentSubSong(0), setCurrentInstrument(0), and reads
    // <path>.vstfx: 'VSTX' (else OM_Error_File(239) on the .vstfx name),
    // 'FXGR' then per sub-song, per mix group (SubSong+5524) plugin, chunks
    // 'DATA' len bytes -> PluginHost::addInstance, 'FXGR' next group,
    // 'ENDF' end. Throws OM_Error / OM_Error_File.
    static std::unique_ptr<Song> loadSongFile(const std::string& path);
};

} // namespace med
