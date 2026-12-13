// The PlayPosition methods symbols.json classifies in core.player: the
// copy constructor, the locked getters and the playing-sequence walk the
// sequencer (Player::doTick) advances with. Declared in med/Song.h.
//
// seekPlaySeqPos runs with the position's lock already held by its callers
// (advanceLine, restartAt, nextPlaySeqPosAtLine, PlayPosition::command).
#include "med/Song.h"

namespace med {

namespace {

// MED's `idx < size ? vec[idx] : 0` with an unsigned compare.
PlaySeq* playSeqAt(const SubSong* ss, int32_t idx)
{
    return uint32_t(idx) < ss->playSeqs.size() ? ss->playSeqs[uint32_t(idx)].get() : nullptr;
}

const Block* blockAt(const SubSong* ss, int32_t idx)
{
    return uint32_t(idx) < ss->blocks.size() ? ss->blocks[uint32_t(idx)].get() : nullptr;
}

} // namespace

// 0x434990
PlayPosition::PlayPosition(const PlayPosition& o)
{
    std::lock_guard<std::recursive_mutex> g1(lock);
    std::lock_guard<std::recursive_mutex> g2(o.lock);
    block = o.block;
    line = o.line;
    playSeq = o.playSeq;
    sectionPos = o.sectionPos;
    playSeqPos = o.playSeqPos;
    blockOnly = o.blockOnly;
    subSong = o.subSong;
    flag = o.flag;
}

// 0x433610 (symbols: field44)
int PlayPosition::getPlaySeqPos() const
{
    std::lock_guard<std::recursive_mutex> g(lock);
    return playSeqPos;
}

// 0x433630 (symbols: field40)
int PlayPosition::getSectionPos() const
{
    std::lock_guard<std::recursive_mutex> g(lock);
    return sectionPos;
}

// 0x43FE10
// Walks the playing sequence from `pos` to the next block entry. Past the
// sequence's end it moves to the next section (back to section 0 after the
// last); after the 5th wrap it gives up with block 0. A POSJUMP (type 2)
// entry sets the position (at most 10 of them; later ones go to the
// filter). Any other command goes to `filter`: true stops the walk there,
// and the block becomes the command entry's value (MED's behaviour, kept).
void PlayPosition::seekPlaySeqPos(int pos, PlaySeqFilter filter)
{
    playSeqPos = pos;
    uint32_t jumps = 0;
    uint32_t wraps = 0;
    int32_t value = 0;
    for (;;) {
        const PlaySeq* ps = playSeqAt(subSong, playSeq);
        if (!ps) {
            // MED dereferenced the null playseq (crash). Port: give up.
            block = 0;
            return;
        }
        if (uint32_t(playSeqPos) >= ps->entries.size()) {
            if (wraps++ > 3) {
                block = 0;
                return;
            }
            ++sectionPos;
            playSeqPos = 0;
            if (uint32_t(sectionPos) >= subSong->sections.size())
                sectionPos = 0;
            if (uint32_t(sectionPos) >= subSong->sections.size()) {
                // No section at all: MED read through a null pointer.
                block = 0;
                return;
            }
            playSeq = subSong->sections[uint32_t(sectionPos)];
            ps = playSeqAt(subSong, playSeq);
            if (!ps) {
                block = 0;
                return;
            }
        }
        PlaySeqEntry* e = uint32_t(playSeqPos) < ps->entries.size()
                              ? ps->entries[uint32_t(playSeqPos)].get() : nullptr;
        if (!e)
            continue;   // empty playseq after a wrap (MED crashed): wrap again
        const int32_t type = e->type;
        value = e->value;
        if (type <= 0)
            break;
        if (type == 2 && jumps++ < 10) {
            playSeqPos = value;
        } else {
            if (filter && filter(e))
                break;
            ++playSeqPos;
        }
    }
    block = value;
}

// 0x43FF50
void PlayPosition::advanceLine(PlaySeqFilter filter)
{
    std::lock_guard<std::recursive_mutex> g(lock);
    ++line;
    const Block* b = blockAt(subSong, block);
    if (line >= (b ? b->numLines : 0)) {
        line = 0;
        if (!blockOnly)
            seekPlaySeqPos(playSeqPos + 1, filter);
    }
}

// 0x43FFF0 (not a function in IDA; ported from the disassembly)
void PlayPosition::nextPlaySeqPosAtLine(int newLine, PlaySeqFilter filter)
{
    std::lock_guard<std::recursive_mutex> g(lock);
    if (!blockOnly)
        seekPlaySeqPos(playSeqPos + 1, filter);
    line = newLine;
    const Block* b = blockAt(subSong, block);
    if (line >= (b ? b->numLines : 0))
        line = 0;
}

// 0x4400A0
void PlayPosition::restartAt(int pos, PlaySeqFilter filter)
{
    std::lock_guard<std::recursive_mutex> g(lock);
    if (!blockOnly)
        seekPlaySeqPos(pos, filter);
    line = 0;
}

} // namespace med
