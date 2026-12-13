// SubSong methods classified core.song: construction, the settings setters
// (with the control refreshes MED did), and the block / playing sequence /
// section / MIDI message list edits. The position lives in `position`
// (PlayPosition, its own lock); list edits that the player can see take
// that lock, MIDI message edits app().songLock, as in MED.
#include "med/AppState.h"
#include "med/Host.h"
#include "med/MidiOut.h"
#include "med/MixGroup.h"
#include "med/Player.h"
#include "med/Song.h"

#include <algorithm>
#include <mutex>

namespace med {

namespace {

using Guard = std::lock_guard<std::recursive_mutex>;

// dword_D4FBD8: the sub-song controls refreshed when the song changes.
constexpr int kSubSongCtrlIds[] = {1055, 1057, 1059, 1315, 1317, 1061, 1121, 1122, 1062, 1124, 1126, 1237,
                                   1343, 1235, 1239, 1413, 1417, 1421, 1423, 1412, 1457, 1463, 1464, 1465, 1471};
// dword_D4FB08: the MIDI message editor's controls.
constexpr int kMidiMsgCtrlIds[] = {1457, 1463, 1464, 1465, 1471};

template <size_t N>
void refreshControls(const int (&ids)[N])
{
    for (int id : ids)
        host().refreshControl(id);
}

// MED's vector helpers inserted at begin() + index without a range check;
// an index past the end appends here.
template <typename V, typename T>
void insertAt(V& v, size_t idx, T&& value)
{
    v.insert(v.begin() + std::ptrdiff_t(std::min(idx, v.size())), std::forward<T>(value));
}

void setPlayerTempo(const TempoSettings& t)
{
    if (Player* p = app().player.get())
        p->setTempo(t);
}

} // namespace

// 0x441DA0
SubSong::SubSong(bool empty)
{
    mixGroups = std::make_unique<MixGroupList>();
    position.subSong = this;
    // MED wrote the defaults through the inlined track setters, which
    // notify the track window for every track.
    for (int t = 0; t < MaxTracks; ++t) {
        setTrackVolume(t, 64);
        setTrackPan(t, 0);
        trackName[size_t(t)].clear();
    }
    flags = 4;
    name = loadStr(364);
    unk6004 = 0;
    curMidiDump = 0;
    if (!empty) {
        blocks.push_back(std::make_unique<Block>(64, 4, 1));
        host().notify(MainMsg::SongChanged);
        sections.push_back(0);
        host().notify(MainMsg::RefreshPosition);
        auto ps = std::make_unique<PlaySeq>();
        playSeqs.push_back(std::move(ps));
        host().notify(MainMsg::RefreshPosition);
        playSeqs.back()->entries.push_back(std::make_unique<PlaySeqEntry>());
    }
}

// 0x441C40: the mix groups, MIDI dumps, name and the lists go with their owners.
SubSong::~SubSong() = default;

// 0x434AF0: MED took a char* and used string 364 for null.
void SubSong::setName(const std::string& n)
{
    name = n;
    host().notify(MainMsg::TitleChanged);
    host().refreshControl(1055);
    host().refreshControl(1333);
    host().refreshControl(1332);
}

// 0x434AB0 (symbols: Instrument::setMidiByte102)
void SubSong::setBpmMode(uint8_t on)
{
    tempo.bpmMode = on;
    setPlayerTempo(tempo);
    host().refreshControl(1235);
}

// 0x434B80
void SubSong::setFlag10(bool on)
{
    MidiOut* mo = app().midiOut.get();
    if (on) {
        flags |= 0x10;
        if (mo)
            mo->sendGMSystemOn(false);
    } else {
        if (mo)
            mo->sendGMSystemOff(false);
        flags &= uint8_t(~0x10);
    }
}

// 0x434BD0
void SubSong::setFlag8(bool on)
{
    if (on)
        flags |= 8;
    else
        flags &= uint8_t(~8);
    if (Player* p = app().player.get())
        p->updateMasterVolume();
}

// 0x434C10: char[81] per track in MED (strncpy 80).
void SubSong::setTrackName(int track, const std::string& n)
{
    trackName[size_t(track)] = n.substr(0, 80);
    host().notify(MainMsg::TrackHeader, uintptr_t(track));
}

// 0x434C60 (symbols: refreshUndoState). MED also redrew the track
// properties window (TrackPropsWin::updateAll); SongChanged covers it here.
void SubSong::onPlaySeqListChanged()
{
    refreshControls(kSubSongCtrlIds);
    host().notify(MainMsg::SongChanged);
    host().reinitControl(0x506);
    host().reinitControl(0x50B);
    host().refreshControl(1288);
    // Unsigned clamp of the current mix group to count - 1.
    uint32_t cur = uint32_t(mixGroups->curGroup);
    const uint32_t last = uint32_t(mixGroups->groups.size()) - 1;
    if (cur >= last)
        cur = last;
    mixGroups->curGroup = int32_t(cur);
    refreshControls(g_mixGroupCtrlIds);
}

// 0x434CE0: MED posted 0x810E from other threads and updated the track
// window directly on the UI thread; the host does either.
void SubSong::setTrackVolume(int track, uint8_t vol)
{
    trackVolume[size_t(track)] = vol;
    host().notify(MainMsg::TrackProps, 0, track);
}

// 0x434D50
void SubSong::setTrackPan(int track, int8_t pan)
{
    trackPan[size_t(track)] = pan;
    host().notify(MainMsg::TrackProps, 0, track);
}

// 0x437450
void SubSong::setTempo(uint16_t bpm)
{
    uint16_t v = bpm;
    if (!v)
        v = 1;
    else if (v > 240)
        v = 240;
    tempo.tempo = v;
    setPlayerTempo(tempo);
    host().refreshControl(1237);
}

// 0x4374A0: no Mixer::setTempo here (MED does not call it).
void SubSong::setTicksPerLine(uint16_t v)
{
    if (!v)
        v = 1;
    else if (v > 32)
        v = 32;
    tempo.ticksPerLine = v;
    host().refreshControl(1343);
}

// 0x4374E0
void SubSong::setLinesPerBeat(uint8_t v)
{
    if (!v)
        tempo.linesPerBeat = 1;
    else
        tempo.linesPerBeat = v > 32 ? 32 : v;
    setPlayerTempo(tempo);
    host().refreshControl(1239);
}

// 0x437540
void SubSong::setNumTracks(unsigned n)
{
    if (Player* p = app().player.get())
        p->stop();
    if (!n)
        numTracks = 1;
    else
        numTracks = n <= 64 ? int32_t(n) : 64;
    host().reinitControl(0x50B);
}

// 0x437590
void SubSong::setMasterVolume(int16_t v)
{
    if (v < 1)
        v = 1;
    else if (v > 800)
        v = 800;
    masterVolume = v;
    if (Player* p = app().player.get())
        p->updateMasterVolume();
}

// 0x4375D0
void SubSong::setSongVolume(uint8_t v)
{
    if (!v)
        songVolume = 1;
    else
        songVolume = v > 64 ? 64 : v;
    host().refreshControl(1121);
    host().refreshControl(1122);
}

// 0x438520
void SubSong::setCurrentMidiMessage(unsigned idx)
{
    if (idx < midiDumps.size())
        curMidiDump = int32_t(idx);
    refreshControls(kMidiMsgCtrlIds);
}

// 0x43C350: the player plays dumps under the song lock.
void SubSong::deleteMidiMessage(unsigned idx)
{
    Guard g(app().songLock);
    if (idx < midiDumps.size()) {
        std::unique_ptr<MidiDump> d = std::move(midiDumps[idx]);
        midiDumps.erase(midiDumps.begin() + std::ptrdiff_t(idx));
        // MED cleared the buffer under the dump's own lock before deleting it.
        std::lock_guard<std::mutex> dl(d->lock);
        d->data.clear();
    }
    const uint32_t n = uint32_t(midiDumps.size());
    if (uint32_t(curMidiDump) >= n)
        curMidiDump = int32_t(n - 1);
    if (curMidiDump < 0)
        curMidiDump = 0;
    refreshControls(kMidiMsgCtrlIds);
}

// 0x440D10
void SubSong::insertMidiMessage(std::unique_ptr<MidiDump> m, int idx)
{
    Guard g(app().songLock);
    insertAt(midiDumps, size_t(uint32_t(idx)), std::move(m));
    refreshControls(kMidiMsgCtrlIds);
}

// 0x441AD0: no song lock here (MED's push_back).
void SubSong::appendMidiMessage(std::unique_ptr<MidiDump> m)
{
    midiDumps.push_back(std::move(m));
    refreshControls(kMidiMsgCtrlIds);
}

// 0x4A7E10 (symbols: insertMidiDump)
void SubSong::insertMidiDumpAtCurrent(std::unique_ptr<MidiDump> d)
{
    insertMidiMessage(std::move(d), curMidiDump);
}

// 0x43E440
void SubSong::destroyPlaySeq(PlaySeq* ps)
{
    playSeqs.erase(std::remove_if(playSeqs.begin(), playSeqs.end(),
                                  [ps](const std::unique_ptr<PlaySeq>& p) { return p.get() == ps; }),
                   playSeqs.end());
}

// 0x43EFD0
PlaySeq* SubSong::getCurrentPlaySeq()
{
    uint32_t idx;
    {
        Guard g(position.lock);
        idx = uint32_t(position.playSeq);
    }
    return idx < playSeqs.size() ? playSeqs[idx].get() : nullptr;
}

// 0x4405F0: sections pointing at idx or later move up with the inserted
// sequence. No position lock (MED takes none here).
void SubSong::insertPlaySeq(std::unique_ptr<PlaySeq> ps, unsigned idx)
{
    insertAt(playSeqs, idx, std::move(ps));
    for (int32_t& s : sections) {
        if (uint32_t(s) >= idx)
            s = int32_t(uint32_t(s) + 1);
    }
    position.validate();
    host().notify(MainMsg::RefreshPosition);
}

// 0x4406A0
void SubSong::deletePlaySeq(unsigned idx)
{
    if (playSeqs.size() <= 1)
        return;
    Guard g(position.lock);
    destroyPlaySeq(idx < playSeqs.size() ? playSeqs[idx].get() : nullptr);
    for (int32_t& s : sections) {
        uint32_t v = uint32_t(s);
        if (v > idx)
            --v;
        if (v >= playSeqs.size())
            v = uint32_t(playSeqs.size()) - 1;
        s = int32_t(v);
    }
    position.validate();
    host().notify(MainMsg::RefreshPosition);
}

// 0x441660
void SubSong::appendPlaySeq(std::unique_ptr<PlaySeq> ps)
{
    playSeqs.push_back(std::move(ps));
    host().notify(MainMsg::RefreshPosition);
}

// 0x4407F0: inserting at or before the cursor keeps the cursor on its entry.
void SubSong::insertPlaySeqEntry(std::unique_ptr<PlaySeqEntry> e, unsigned pseq, unsigned pos)
{
    if (!e)
        return;
    Guard g(position.lock);
    PlaySeq* ps = pseq < playSeqs.size() ? playSeqs[pseq].get() : nullptr;
    if (!ps)
        return;   // MED would dereference null
    insertAt(ps->entries, pos, std::move(e));
    if (pseq == uint32_t(position.playSeq)) {
        if (uint32_t(position.playSeqPos) >= pos)
            position.setPlaySeqPos(position.playSeqPos + 1);
        host().notify(MainMsg::RefreshPosition);
    }
}

// 0x441760
void SubSong::appendPlaySeqEntry(std::unique_ptr<PlaySeqEntry> e, unsigned pseq)
{
    if (!e)
        return;
    PlaySeq* ps = pseq < playSeqs.size() ? playSeqs[pseq].get() : nullptr;
    if (!ps)
        return;   // MED would dereference null
    ps->entries.push_back(std::move(e));
    int32_t cur;
    {
        Guard g(position.lock);
        cur = position.playSeq;
    }
    if (pseq == uint32_t(cur))
        host().notify(MainMsg::RefreshPosition);
}

// 0x440970
void SubSong::deletePlaySeqEntry(unsigned pseq, unsigned pos)
{
    Guard g(position.lock);
    PlaySeq* ps = pseq < playSeqs.size() ? playSeqs[pseq].get() : nullptr;
    if (!ps)
        return;   // MED would dereference null
    if (ps->entries.size() <= 1)
        return;
    if (pos < ps->entries.size())
        ps->entries.erase(ps->entries.begin() + std::ptrdiff_t(pos));
    if (pseq == uint32_t(position.playSeq)) {
        if (uint32_t(position.playSeqPos) > pos)
            position.setPlaySeqPos(position.playSeqPos - 1);
        position.validate();
        host().notify(MainMsg::RefreshPosition);
    }
}

// 0x48CAA0 (symbols: fn_48CAA0)
void SubSong::appendPlaySeqEntryToCurrent(std::unique_ptr<PlaySeqEntry> e)
{
    int32_t cur;
    {
        Guard g(position.lock);
        cur = position.playSeq;
    }
    appendPlaySeqEntry(std::move(e), unsigned(cur));
}

// 0x48CAE0 (symbols: fn_48CAE0)
void SubSong::deletePlaySeqEntryFromCurrent(unsigned pos)
{
    int32_t cur;
    {
        Guard g(position.lock);
        cur = position.playSeq;
    }
    deletePlaySeqEntry(unsigned(cur), pos);
}

// 0x440930: MED skipped a null entry; an int always goes in.
void SubSong::insertSection(int32_t playSeq, int idx)
{
    insertAt(sections, size_t(uint32_t(idx)), playSeq);
    host().notify(MainMsg::RefreshPosition);
}

// 0x4417E0
void SubSong::appendSection(int32_t playSeq)
{
    sections.push_back(playSeq);
    host().notify(MainMsg::RefreshPosition);
}

// 0x440AC0
void SubSong::deleteSection(unsigned idx)
{
    Guard g(position.lock);
    if (sections.size() <= 1)
        return;
    if (idx < sections.size())
        sections.erase(sections.begin() + std::ptrdiff_t(idx));
    if (uint32_t(position.sectionPos) > idx)
        position.setSectionPos(position.sectionPos - 1);
    position.validate();
    host().notify(MainMsg::RefreshPosition);
}

// 0x4416A0
void SubSong::resetSections()
{
    Guard g(position.lock);
    position.setSectionPos(0);
    if (!sections.empty())
        sections[0] = 0;   // MED writes through a null pointer when there is none
    while (sections.size() > 1)
        deleteSection(1);
}

// 0x440BB0: block entries (type <= 0) at or after idx are renumbered.
void SubSong::insertBlock(std::unique_ptr<Block> b, unsigned idx)
{
    Guard g(position.lock);
    insertAt(blocks, idx, std::move(b));
    for (auto& ps : playSeqs) {
        for (auto& e : ps->entries) {
            if (e->type <= 0 && uint32_t(e->value) >= idx)
                e->value = int32_t(uint32_t(e->value) + 1);
        }
    }
    host().notify(MainMsg::SongChanged);
}

// 0x441820
void SubSong::appendBlock(std::unique_ptr<Block> b)
{
    blocks.push_back(std::move(b));
    host().notify(MainMsg::SongChanged);
}

// 0x441850: entries playing the deleted block are removed, unless it is a
// sequence's only entry (then it is clamped to the last block); later
// blocks are renumbered. MED leaked the removed entries; here they go.
void SubSong::deleteBlock(unsigned idx)
{
    debugTrace("Deleting block %d\n", int(idx));
    if (blocks.size() <= 1) {
        host().showStatusTimed(loadStr(296));
        return;
    }
    Guard g(position.lock);
    if (idx < blocks.size())
        blocks.erase(blocks.begin() + std::ptrdiff_t(idx));
    for (uint32_t p = 0; p < playSeqs.size(); ++p) {
        debugTrace("Examining PSEQ %d of %d\n", int(p), int(playSeqs.size()));
        auto& entries = playSeqs[p]->entries;
        uint32_t i = 0;
        while (i < entries.size()) {
            // MED prints the number of sequences here, not of entries.
            debugTrace("Examining sequence %d of %d\n", int(i), int(playSeqs.size()));
            PlaySeqEntry& e = *entries[i];
            if (e.type > 0) {
                ++i;
                continue;
            }
            uint32_t v = uint32_t(e.value);
            if (v == idx && entries.size() > 1) {
                entries.erase(entries.begin() + std::ptrdiff_t(i));
                continue;
            }
            if (v > idx)
                --v;
            if (v >= blocks.size())
                v = uint32_t(blocks.size()) - 1;
            e.value = int32_t(v);
            ++i;
        }
    }
    position.validate();
    AppState& a = app();
    if (a.player && a.player->playing)
        a.player->playPos.validate();
    host().notify(MainMsg::SongChanged);
}

// 0x440900
void SubSong::validatePosition()
{
    position.validate();
}

// 0x440910
void SubSong::setPosition(const PlayPosition& p)
{
    position = p;
}

// 0x440920
void SubSong::positionCommand(int cmd)
{
    position.command(cmd);
}

// 0x442CA0
int SubSong::getCurrentBlockIndex() const
{
    Guard g(position.lock);
    return position.block;
}

// 0x442CD0
int SubSong::getCurrentLine() const
{
    Guard g(position.lock);
    return position.line;
}

// 0x444EE0
Block* SubSong::getCurrentBlock()
{
    uint32_t b;
    {
        Guard g(position.lock);
        b = uint32_t(position.block);
    }
    return b < blocks.size() ? blocks[b].get() : nullptr;
}

// 0x440DA0: every entry's value counts as a block number, whatever its
// type (MED's quirk; an out-of-range value would crash MED, it adds 0 here).
unsigned SubSong::getTotalLines() const
{
    unsigned total = 0;
    for (int32_t s : sections) {
        const PlaySeq* ps = uint32_t(s) < playSeqs.size() ? playSeqs[uint32_t(s)].get() : nullptr;
        if (!ps)
            continue;
        for (const auto& e : ps->entries) {
            const uint32_t v = uint32_t(e->value);
            if (v < blocks.size())
                total += unsigned(blocks[v]->numLines);
        }
    }
    return total;
}

// 0x49F590
int SubSong::maxNumTracks() const
{
    int m = 0;
    for (const auto& b : blocks) {
        if (b->numTracks >= m)
            m = b->numTracks;
    }
    return m;
}

} // namespace med
