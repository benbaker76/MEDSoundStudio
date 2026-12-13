#include "med/SongLoader.h"

#include <ancient/ancient.hpp>

#include <fstream>
#include <iterator>

#include "Formats/ItLoader.h"
#include "Formats/Lzo1x.h"
#include "Formats/ModLoader.h"
#include "Formats/S3mLoader.h"
#include "Formats/SmfLoader.h"
#include "Formats/XmLoader.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MmdLoader.h"
#include "med/Song.h"
#include "med/VstFxSidecar.h"

#include <cstring>
#include <filesystem>

namespace med {

namespace {

constexpr uint32_t kIdMThd = 0x4D546864;   // 'MThd'
constexpr uint32_t kIdSFCD = 0x53464344;   // 'SFCD'
constexpr uint32_t kIdSFHD = 0x53464844;   // 'SFHD'
constexpr uint32_t kIdXPKF = 0x58504B46;   // 'XPKF'
constexpr uint32_t kIdPP20 = 0x50503230;   // 'PP20'
constexpr uint32_t kIdPX20 = 0x50583230;   // 'PX20'
constexpr uint32_t kIdMED2 = 0x4D454402;   // "MED\2"
constexpr uint32_t kIdMED3 = 0x4D454403;
constexpr uint32_t kIdMED4 = 0x4D454404;
constexpr uint32_t kIdIMPM = 0x494D504D;   // 'IMPM'
constexpr uint32_t kIdExte = 0x45787465;   // 'Exte'
constexpr uint32_t kIdMK = 0x4D2E4B2E;     // 'M.K.'
constexpr uint32_t kIdFLT4 = 0x464C5434;   // 'FLT4'
constexpr uint32_t kIdMK2 = 0x4D214B21;    // 'M!K!'
constexpr uint32_t kIdOCTA = 0x4F435441;   // 'OCTA'
constexpr uint32_t kIdOcta = 0x4F637461;   // 'Octa' ("OctaMEDCmpr0")
constexpr uint32_t kIdSCRM = 0x5343524D;   // 'SCRM'

enum class Format { Packed, Smf, Mmd, It, Xm, Mod, S3m, Unknown };

// The packed file's contents (ancient's decompressors); OM_Error_File(233,
// "Decompression failed!") when it cannot be unpacked.
// OctaMED SoundStudio's compressed modules (the Amiga's; MED for Windows
// could not read them): "OctaMEDCmpr0", the unpacked and packed sizes (32-bit
// little-endian), then the module as an LZO1X stream. The module, or an empty
// vector when the file is not one; OM_Error_File(233) when it is one that
// cannot be unpacked.
std::vector<uint8_t> unpackOctaMedCmpr(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (file.size() < 20 || std::memcmp(file.data(), "OctaMEDCmpr0", 12) != 0)
        return {};
    auto le32 = [&](size_t o) {
        return uint32_t(file[o]) | uint32_t(file[o + 1]) << 8 | uint32_t(file[o + 2]) << 16 | uint32_t(file[o + 3]) << 24;
    };
    const uint32_t rawSize = le32(12), packedSize = le32(16);
    std::vector<uint8_t> raw;
    if (rawSize == 0 || rawSize > (256u << 20) || packedSize > file.size() - 20 ||
        !lzo1x::decompress(file.data() + 20, packedSize, raw, rawSize))
        throw OM_Error_File(loadStr(233), path);
    return raw;
}

std::vector<uint8_t> unpackFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> packed((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
        ancient::Decompressor d(packed, true, true);
        return d.decompress(true);
    } catch (const ancient::Error&) {
        throw OM_Error_File(loadStr(233), path);
    }
}

} // namespace

// 0x46ED40
std::unique_ptr<Song> SongLoader::loadSongFile(const std::string& path)
{
    auto song = std::make_unique<Song>(true);
    {
        MFile file(path, false, false, false);
        uint32_t id = file.readBE32();
        // Port: MED refused packed files (string 234, "It must be
        // decompressed on the Amiga"). Here XPK, PowerPacker (PP20 / PX20)
        // and the SFHD / SFCD packers are unpacked with ancient
        // (third_party/ancient), OctaMED SoundStudio's own "OctaMEDCmpr0"
        // modules with Formats/Lzo1x, and the song is read from the
        // unpacked bytes.
        std::unique_ptr<MFile> unpacked;
        if (id == kIdSFHD || id == kIdXPKF || id == kIdSFCD || id == kIdPP20 || id == kIdPX20) {
            unpacked = std::make_unique<MFile>(unpackFile(path), path);
            id = unpacked->readBE32();
        } else if (id == kIdOcta) {
            if (std::vector<uint8_t> raw = unpackOctaMedCmpr(path); !raw.empty()) {
                unpacked = std::make_unique<MFile>(std::move(raw), path);
                id = unpacked->readBE32();
            }
        }
        MFile& f = unpacked ? *unpacked : file;
        Format format = Format::Unknown;
        int modChannels = 0;

        // The id tests in MED's order.
        if (id == kIdSFHD || id == kIdXPKF || id == kIdSFCD || id == kIdPP20 || id == kIdPX20)
            format = Format::Packed;
        else if (id == kIdMThd)
            format = Format::Smf;
        else if (id == kIdMED4)
            throw OM_Error_File(loadStr(237), path);
        else if (id > 0x4D4D442F && id <= 0x4D4D4433)  // 'MMD0'..'MMD3'
            format = Format::Mmd;
        else if (id == kIdMED3)
            throw OM_Error_File(loadStr(236), path);
        else if (id == kIdIMPM)
            format = Format::It;
        else if (id == kIdMED2)
            // MED threw here; the IT loader call that followed is dead code.
            throw OM_Error_File(loadStr(235), path);

        if (format == Format::Packed)
            throw OM_Error_File(loadStr(234), path);

        if (format == Format::Unknown) {
            if ((id & 0xFFFFFF00) == 0x4D4D4400 && uint8_t(id) > '3')
                throw OM_Error_File(loadStr(238), path);
            if (id == kIdExte) {
                char text[14] = {};
                f.read(text, 13);
                if (!std::strcmp(text, "nded module: "))
                    format = Format::Xm;
            }
        }
        if (format == Format::Unknown) {
            f.seek(1080);
            const uint32_t tag = f.readBE32();
            if (tag == kIdMK || tag == kIdFLT4 || tag == kIdMK2) {
                format = Format::Mod;
                modChannels = 4;
            } else if (tag == kIdOCTA) {
                format = Format::Mod;
                modChannels = 8;
            } else if ((tag & 0xFFFFFF) == 0x43484E) {  // 'xCHN'
                const unsigned digit = tag >> 24;
                if (digit - 0x31 <= 8 && digit - 0x30 != 0) {
                    format = Format::Mod;
                    modChannels = int(digit - 0x30);
                }
            }
            // MED.exe then compared `movzx edx, ax` with 0x48430000 ("..CH"
            // two-digit MODs, 0x46EFF6): never equal, so the branch behind
            // it (hidden by nanomites) never ran. Those files fall through.
        }
        if (format == Format::Unknown) {
            f.seek(44);
            if (f.readBE32() == kIdSCRM) {
                f.seek(28);
                if (f.readBE16() == 0x1A10)
                    format = Format::S3m;
            }
        }

        switch (format) {
        case Format::Smf: SmfLoader::load(*song, f); break;
        case Format::Mmd: MmdLoader::loadMMD(f, *song, id); break;
        case Format::It: ItLoader::load(*song, f); break;
        case Format::Xm: XmLoader::load(*song, f); break;
        case Format::Mod: ModLoader::load(*song, f, modChannels); break;
        case Format::S3m: S3mLoader::load(*song, f); break;
        default: throw OM_Error_File(loadStr(239), path);
        }
    }
    song->setCurrentSubSong(0);
    song->setCurrentInstrument(0);

    // The VST effect sidecar. MED opened it unconditionally; how it got
    // past a missing file is hidden (nanomites in the MFile constructor):
    // the port loads it only when it exists.
    const std::string fxPath = VstFxSidecar::pathFor(path);
    std::error_code ec;
    if (std::filesystem::exists(fxPath, ec)) {
        MFile fx(fxPath, false, false, false);
        VstFxSidecar sidecar;
        sidecar.read(fx, fxPath);
        sidecar.apply(*song);
    }
    return song;
}

} // namespace med
