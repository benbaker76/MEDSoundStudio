// ProgKeys.cfg (0x46F970 / 0x46FCD0, classified io.config): 'OMK1', then
// per key a 'Key'+n chunk (8 bytes: note, instrument, 0, command, arg1,
// arg2, field mask BE16) or an 'Rng'+n chunk (lines, tracks, command pages
// as BE32, then per cell note, instrument, BE16 0 and per page command,
// arg1, arg2, 0). Chunks are {id BE32, length BE32, data}.
#include "med/ProgKeys.h"

#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"

namespace med {

namespace {
constexpr uint32_t MagicOMK1 = 0x4F4D4B31;  // 'OMK1'
constexpr uint32_t ChunkKey = 0x4B657900;   // 'Key' + n
constexpr uint32_t ChunkRng = 0x526E6700;   // 'Rng' + n
} // namespace

// 0x46F970
void ProgKeys::load(const std::string& path)
{
    MFile f(path, false);
    uint32_t magic = f.readBE32();
    int32_t size = f.getSize();
    if ((magic & 0xFFFFFF00) != 0x4F4D4B00)
        throw OM_Error_File(loadStr(635), std::string());
    if (magic != MagicOMK1)
        throw OM_Error_File(loadStr(636), std::string());

    for (;;) {
        int32_t pos = f.tell();
        if (pos + 4 >= size)
            break;
        uint32_t id = f.readBE32();
        int32_t len = int32_t(f.readBE32());
        unsigned k = id & 0xFF;
        if ((id & 0xFFFFFF00) == ChunkKey) {
            if (k < unsigned(NumKeys)) {
                uint8_t note = f.readU8();
                if (note > 0x84)
                    note = 0;
                uint8_t instr = f.readU8();
                if (instr > 0x3F)
                    instr = 0;
                notes[k] = uint16_t(note | instr << 8);
                f.readU8();
                uint8_t cmd = f.readU8();
                uint16_t args = f.readBE16();
                // bytes +24.. +26 of the key's command dword; +27 kept
                cmds[k] = (cmds[k] & 0xFF000000u) | uint32_t(cmd) | uint32_t(args >> 8) << 8 |
                          uint32_t(args & 0xFF) << 16;
                masks[k] = int16_t(f.readBE16());
            }
        } else if ((id & 0xFFFFFF00) == ChunkRng && k < unsigned(NumKeys)) {
            int32_t lines = int32_t(f.readBE32());
            int32_t tracks = int32_t(f.readBE32());
            int32_t pages = int32_t(f.readBE32());
            auto r = std::make_unique<Block>(lines, tracks, pages);
            for (int32_t i = 0; i < lines; ++i) {
                for (int32_t j = 0; j < tracks; ++j) {
                    uint8_t note = f.readU8();
                    if (note <= 0x84)
                        r->note(i, j).note = note;
                    uint8_t instr = f.readU8();
                    if (instr <= 0x3F)
                        r->note(i, j).instr = instr;
                    f.readBE16();
                    for (int32_t p = 0; p < pages; ++p) {
                        uint8_t cmd = f.readU8();
                        uint16_t args = f.readBE16();
                        f.readU8();
                        CmdCell& c = r->cmd(p, i, j);
                        c.cmd = cmd;
                        c.arg1 = uint8_t(args >> 8);
                        c.arg2 = uint8_t(args);
                    }
                }
            }
            rangeFlags[k] = true;
            ranges[k] = std::move(r);
        }
        f.seek(len + pos + 8);
    }
}

// 0x46FCD0
void ProgKeys::save(const std::string& path) const
{
    MFile f(path, true);
    f.writeBE32(MagicOMK1);
    for (unsigned k = 0; k < unsigned(NumKeys); ++k) {
        // MED dereferenced the range unchecked when the flag was set.
        if (rangeFlags[k] && ranges[k]) {
            const Block& r = *ranges[k];
            f.writeBE32(k | ChunkRng);
            f.writeBE32(uint32_t(4 * r.numTracks * r.numLines * (r.numCmdPages + 1) + 12));
            f.writeBE32(uint32_t(r.numLines));
            f.writeBE32(uint32_t(r.numTracks));
            f.writeBE32(uint32_t(r.numCmdPages));
            for (int32_t i = 0; i < r.numLines; ++i) {
                for (int32_t j = 0; j < r.numTracks; ++j) {
                    const NoteCell& n = r.notes[size_t(j + i * r.numTracks)];
                    f.writeU8(n.note);
                    f.writeU8(n.instr);
                    f.writeBE16(0);
                    for (int32_t p = 0; p < r.numCmdPages; ++p) {
                        const CmdCell& c = r.cmdPages[size_t(p)][size_t(j + i * r.numTracks)];
                        f.writeU8(c.cmd);
                        f.writeU8(c.arg1);
                        f.writeU8(c.arg2);
                        f.writeU8(0);
                    }
                }
            }
        } else {
            f.writeBE32(k | ChunkKey);
            f.writeBE32(8);
            f.writeU8(uint8_t(notes[k]));
            f.writeU8(uint8_t(notes[k] >> 8));
            f.writeU8(0);
            f.writeU8(uint8_t(cmds[k]));
            f.writeU8(uint8_t(cmds[k] >> 8));
            f.writeU8(uint8_t(cmds[k] >> 16));
            f.writeBE16(uint16_t(masks[k]));
        }
    }
}

} // namespace med
