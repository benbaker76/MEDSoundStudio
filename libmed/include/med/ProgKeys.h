// The 12 programmable keys (MED's ProgKeys, 160 bytes embedded in g_app at
// +23836, med::app().progKeys): each key holds either a note cell + command
// cell written through a field mask, or a Range (a Block) pasted at the
// tracker cursor. Saved in ProgKeys.cfg ('OMK1', 'Key'+n / 'Rng'+n chunks)
// by io.config.
#pragma once

#include "med/Song.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>

namespace med {

class ProgKeys {
public:
    static constexpr int NumKeys = 12;

    // +0: per key {note, instr} as one word (note low byte, as NoteCell in memory).
    std::array<uint16_t, NumKeys> notes{};
    // +24: per key {cmd, arg1 (hi), arg2 (lo), 0} as one dword (CmdCell in memory).
    std::array<uint32_t, NumKeys> cmds{};
    // +72: per key, the range (MED: Range* = Block*).
    std::array<std::unique_ptr<Block>, NumKeys> ranges;
    // +120: per key, true when the key pastes its range.
    std::array<bool, NumKeys> rangeFlags{};
    // +132: per key, the field mask for noteCellApplyReplace (0x4435E0, core.ops).
    std::array<int16_t, NumKeys> masks{};
    // +156
    int32_t curKey = 0;

    // 0x470430: all keys empty, curKey 0, then load("ProgKeys.cfg").
    ProgKeys();
    // 0x46F930: deletes the 12 ranges.
    ~ProgKeys() = default;
    ProgKeys(const ProgKeys&) = delete;
    ProgKeys& operator=(const ProgKeys&) = delete;

    bool isRange(int key) const { return rangeFlags[size_t(key)]; }          // 0x46F400
    bool isRangeCurrent() const { return isRange(curKey); }                  // 0x46F410
    uint16_t getNote(int key) const { return notes[size_t(key)]; }           // 0x46F420
    uint16_t getNoteCurrent() const { return getNote(curKey); }              // 0x46F440
    uint32_t getCmd(int key) const { return cmds[size_t(key)]; }             // 0x46F460
    uint32_t getCmdCurrent() const { return getCmd(curKey); }                // 0x46F480
    int16_t getMask(int key) const { return masks[size_t(key)]; }            // 0x46F4A0 (symbols: getFlags)
    int16_t getMaskCurrent() const { return getMask(curKey); }               // 0x46F4B0
    void setNote(int key, const uint16_t& v) { notes[size_t(key)] = v; }     // 0x46F4C0
    void setNoteCurrent(const uint16_t& v) { setNote(curKey, v); }           // 0x46F4E0
    void setCmd(int key, const uint32_t& v) { cmds[size_t(key)] = v; }       // 0x46F500
    void setCmdCurrent(const uint32_t& v) { setCmd(curKey, v); }             // 0x46F520
    void setMask(int key, int16_t v) { masks[size_t(key)] = v; }             // 0x46F540 (symbols: setFlags)
    void setMaskCurrent(int16_t v) { setMask(curKey, v); }                   // 0x46F560

    // 0x46F580: marks the key as a range, deletes the old one.
    void setRange(int key, std::unique_ptr<Block> r);
    // 0x46F5D0
    void setRangeCurrent(std::unique_ptr<Block> r);
    // 0x46F620: unmarks, deletes the range.
    void clearRange(int key);
    // 0x46F660
    void clearRangeCurrent();

    // 0x470890: with edit mode on (cfg 1701): pastes the range
    // (Block::pasteArea, flags 1) or writes note / command through the mask
    // at the tracker cursor (app().edit.track, the current sub-song's line,
    // app().edit.cmdPage), redraws, previews the note (Player::queueNote),
    // advances the cursor, app().modified; edit mode off: preview only.
    void apply(int key);

    // io.config (libmed/src/Config/):
    // 0x46F970: 'OMK1' (strings 635 / 636 on errors), 'Key'+n, 'Rng'+n chunks.
    void load(const std::string& path);
    // 0x46FCD0
    void save(const std::string& path) const;
};

// On app().progKeys's current key:
// 0x4701B0 (symbols: ProgKeys::clearCurrentKey): note, cmd, mask 0, range cleared; refreshControl(1394).
void progKeysClearCurrent();
// 0x470760 (symbols: ProgKeys::grabFromCursor): note and command cell at the
// tracker cursor into key `key` (range cleared).
void progKeysGrabFromCursor(int key);

} // namespace med
