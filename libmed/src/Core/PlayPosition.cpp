// PlayPosition methods classified core.song: validation, the locked
// setters, the cursor commands and the copies. The sequencer walk
// (seekPlaySeqPos, advanceLine, ...) is core.player's
// (PlayPosition_Sequencer.cpp).
//
// MED compares the indices unsigned against the container sizes, so a
// negative index is clamped to size - 1 like any other out-of-range one.
#include "med/Song.h"

#include <mutex>

namespace med {

namespace {

using Guard = std::lock_guard<std::recursive_mutex>;

uint32_t sizeOf(size_t n) { return uint32_t(n); }

} // namespace

// 0x43F870: section, playing sequence, position in it, block, then line.
void PlayPosition::validate()
{
    SubSong* ss = subSong;
    if (!ss)
        return;
    uint32_t n = sizeOf(ss->sections.size());
    if (uint32_t(sectionPos) >= n)
        sectionPos = int32_t(n - 1);
    n = sizeOf(ss->playSeqs.size());
    if (uint32_t(playSeq) >= n)
        playSeq = int32_t(n - 1);
    // MED dereferences the playing sequence and the block unchecked; a
    // sub-song without them would crash there.
    const PlaySeq* ps = uint32_t(playSeq) < ss->playSeqs.size() ? ss->playSeqs[uint32_t(playSeq)].get() : nullptr;
    if (!ps)
        return;
    n = sizeOf(ps->entries.size());
    if (uint32_t(playSeqPos) >= n)
        playSeqPos = int32_t(n - 1);
    n = sizeOf(ss->blocks.size());
    if (uint32_t(block) >= n)
        block = int32_t(n - 1);
    const Block* b = uint32_t(block) < ss->blocks.size() ? ss->blocks[uint32_t(block)].get() : nullptr;
    if (!b)
        return;
    const int32_t lines = b->numLines;
    if (line >= 0) {
        if (line >= lines)
            line = lines - 1;
    } else {
        line = 0;
    }
}

// 0x43F930
void PlayPosition::setBlock(int b)
{
    Guard g(lock);
    block = b;
    validate();
}

// 0x43F9A0
void PlayPosition::setBlockAtTop(int b)
{
    Guard g(lock);
    block = b;
    line = 0;
    validate();
}

// 0x43FA10
void PlayPosition::setLine(int l)
{
    Guard g(lock);
    line = l;
    validate();
}

// 0x43FA80
void PlayPosition::setBlockAndLine(int b, int l)
{
    Guard g(lock);
    line = l;
    block = b;
    validate();
}

// 0x43FAF0
void PlayPosition::setPlaySeq(int idx)
{
    Guard g(lock);
    playSeq = idx;
    validate();
}

// 0x43FB60
void PlayPosition::setPlaySeqPos(int pos)
{
    Guard g(lock);
    playSeqPos = pos;
    validate();
}

// 0x43FBD0
void PlayPosition::setSectionPos(int pos)
{
    Guard g(lock);
    sectionPos = pos;
    validate();
}

// 0x43FC40
void PlayPosition::set(int section, int ps, int psPos, int b, int l)
{
    Guard g(lock);
    if (section >= 0)
        sectionPos = section;
    if (psPos >= 0)
        playSeqPos = psPos;
    if (ps >= 0)
        playSeq = ps;
    if (b >= 0)
        block = b;
    if (l >= 0)
        line = l;
    validate();
}

// 0x43FCE0: no validate(); the block is assumed to exist (MED does not check).
void PlayPosition::addLines(int n)
{
    Guard g(lock);
    const Block* b = uint32_t(block) < subSong->blocks.size() ? subSong->blocks[uint32_t(block)].get() : nullptr;
    if (!b)
        return;
    line = (n + line) % b->numLines;
}

// 0x43FD70: n > line wraps to the block's end only when n - line < numLines,
// else the line stays.
void PlayPosition::subLines(int n)
{
    Guard g(lock);
    if (n <= line) {
        line -= n;
        return;
    }
    const Block* b = uint32_t(block) < subSong->blocks.size() ? subSong->blocks[uint32_t(block)].get() : nullptr;
    if (!b)
        return;
    const int32_t lines = b->numLines;
    if (lines > n - line)
        line = lines + line - n;
}

// 0x440120
void PlayPosition::command(int cmd)
{
    Guard g(lock);
    switch (cmd) {
    case 0:   // song start
        sectionPos = 0;
        playSeqPos = 0;
        line = 0;
        [[fallthrough]];
    case 1: { // section start: the section's playing sequence, re-seek
        const uint32_t s = uint32_t(sectionPos);
        if (s < subSong->sections.size())
            playSeq = subSong->sections[s];
        seekPlaySeqPos(playSeqPos, nullptr);
        validate();
        break;
    }
    case 2:   // first block
        block = 0;
        line = 0;
        break;
    case 3:   // previous block
        if (block == 0)
            break;
        --block;
        line = 0;
        validate();
        break;
    case 4:   // next block
        ++block;
        line = 0;
        validate();
        break;
    case 5:   // last block
        line = 0;
        block = int32_t(subSong->blocks.size()) - 1;
        break;
    case 6:   // top of block
        line = 0;
        break;
    case 8:   // line down
        ++line;
        validate();
        break;
    case 9:   // line up
        if (line > 0)
            --line;
        break;
    default:
        break;
    }
}

// 0x440240: +24..+52 (flag, position, blockOnly, sub-song) under both locks.
PlayPosition& PlayPosition::operator=(const PlayPosition& o)
{
    if (&o != this) {
        Guard g1(lock);
        Guard g2(o.lock);
        block = o.block;
        line = o.line;
        playSeq = o.playSeq;
        sectionPos = o.sectionPos;
        playSeqPos = o.playSeqPos;
        blockOnly = o.blockOnly;
        subSong = o.subSong;
        flag = o.flag;
        validate();
    }
    return *this;
}

// 0x48FE20 (symbols: assign): the sub-song and blockOnly stay.
void PlayPosition::assignFrom(const PlayPositionData& d)
{
    Guard g(lock);
    block = d.block;
    line = d.line;
    playSeq = d.playSeq;
    sectionPos = d.sectionPos;
    playSeqPos = d.playSeqPos;
    validate();
}

// 0x48FDD0 (symbols: PlayPosition::snapshotFrom)
void PlayPositionData::snapshotFrom(const PlayPosition& p)
{
    Guard g(p.lock);
    block = p.block;
    line = p.line;
    playSeq = p.playSeq;
    sectionPos = p.sectionPos;
    playSeqPos = p.playSeqPos;
    subSong = p.subSong;
}

} // namespace med
