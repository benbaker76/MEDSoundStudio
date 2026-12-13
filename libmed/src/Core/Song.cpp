// Song methods classified core.song: instruments and their samples, the
// current instrument / sub-song, sub-song list edits, instrument
// housekeeping (remove unused, compact, merge a sub-song from another song)
// and the song-wide line counts. The file methods are io.formats'
// (src/Formats/).
#include "med/AppState.h"
#include "med/Errors.h"
#include "med/HighLife.h"
#include "med/Host.h"
#include "med/MixGroup.h"
#include "med/Player.h"
#include "med/ScanInstrsUsed.h"
#include "med/ScanMapInstruments.h"
#include "med/Song.h"

#include <algorithm>
#include <array>

namespace med {

namespace {

// dword_D4FC58
constexpr int kInstrListCtrlIds[] = {1036, 1038};

// An empty slot as MED tests it: type Sample and no sample.
bool slotEmpty(const Song& s, size_t i)
{
    return s.instruments[i].type == InstrumentType::Sample && !s.samples[i];
}

} // namespace

// 0x442640 (Armadillo nanomites at 0x4426BD..: the loop and the window
// lookups were read from the remaining bytes). MED also fetched the
// sample / synth editor and instrument list windows (window ids 2, 6) into
// +10376..+10384; the host gets those notifications instead.
Song::Song(bool empty)
{
    for (int i = 0; i < MaxInstruments; ++i) {
        samples[size_t(i)].reset();
        instruments[size_t(i)].setIndex(i);
        instruments[size_t(i)].setOwner(this);
    }
    curInstrument = 0;
    if (!empty)
        appendSubSong(false);
}

// 0x442780 (inlined in its deleters): samples, names, instruments, then
// the sub-songs (0x4425D0).
Song::~Song() = default;

// 0x41F930
Instrument* Song::instrument(unsigned idx)
{
    return idx < unsigned(MaxInstruments) ? &instruments[idx] : nullptr;
}

// 0x434E00
Instrument* Song::findInstrumentBySample(const Sample* s)
{
    for (size_t i = 0; i < size_t(MaxInstruments); ++i) {
        if (samples[i].get() == s)
            return &instruments[i];
    }
    return nullptr;
}

// 0x436DB0: no range check (MED's).
void Song::setCurrentInstrument(int idx)
{
    curInstrument = idx;
    instruments[size_t(idx)].refresh();
    host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::SelectInstrument, 0, idx);
    host().notifyInstrWindow(InstrWindow::SynthEditor, InstrMsg::SelectInstrument, 0, idx);
    host().notifyInstrWindow(InstrWindow::InstrumentList, InstrMsg::Refresh, 0, idx);
}

// 0x436E20
void Song::refreshCurrentInstrument()
{
    setCurrentInstrument(curInstrument);
}

// 0x436E30
void Song::setInstrumentSample(int idx, std::unique_ptr<Sample> s)
{
    if (s.get() != samples[size_t(idx)].get())
        samples[size_t(idx)] = std::move(s);
    if (idx == curInstrument)
        setCurrentInstrument(curInstrument);
}

// 0x436FB0
void Song::replaceInstrumentSample(int idx, std::unique_ptr<Sample> s)
{
    if (s.get() != samples[size_t(idx)].get())
        samples[size_t(idx)] = std::move(s);
    instruments[size_t(idx)].refresh();
    host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::SampleReplaced, 0, idx);
}

// 0x437030
void Song::removeInstrumentSample(int idx)
{
    samples[size_t(idx)].reset();
    if (idx == curInstrument)
        setCurrentInstrument(curInstrument);
}

// 0x436ED0
void Song::selectLastUsedInstrument()
{
    for (int i = MaxInstruments - 1; i >= 0; --i) {
        if (!slotEmpty(*this, size_t(i))) {
            setCurrentInstrument(i);
            return;
        }
    }
}

// 0x436F10: the nearest empty slot below the current one.
void Song::selectPrevUsedInstrument()
{
    for (int i = curInstrument - 1; i >= 0 && curInstrument > 0; --i) {
        if (slotEmpty(*this, size_t(i))) {
            setCurrentInstrument(i);
            return;
        }
    }
}

// 0x436F60: the nearest empty slot above the current one, up to 62.
void Song::selectNextUsedInstrument()
{
    if (uint32_t(curInstrument) >= 0x3E)
        return;
    for (uint32_t i = uint32_t(curInstrument) + 1; i <= 0x3E; ++i) {
        if (slotEmpty(*this, i)) {
            setCurrentInstrument(int(i));
            return;
        }
    }
}

// 0x4370A0
void Song::refreshAllInstruments()
{
    if (curSubSong)   // MED does not check
        curSubSong->onPlaySeqListChanged();
    setCurrentInstrument(curInstrument);
    for (int i = 0; i < MaxInstruments; ++i)
        host().notify(MainMsg::InstrumentChanged, uintptr_t(i));
    host().notify(MainMsg::InstrumentsChanged);
    for (int id : kInstrListCtrlIds)
        host().refreshControl(id);
}

// 0x4531E0
Sample* Song::getCurrentSample()
{
    return samples[size_t(curInstrument)].get();
}

// The sample of instrument `instr` as Instrument::sample() (0x434920) finds
// it, inlined by MED in the loop setters with the same traces.
static Sample* loopSample(Song& song, unsigned instr)
{
    Instrument* ins = song.instrument(instr);
    if (!ins)
        return nullptr;   // MED dereferences null
    return ins->sample();
}

static void loopChanged(const Sample& s, unsigned instr)
{
    host().refreshControl(1013);
    host().refreshControl(1014);
    host().refreshControl(1015);
    host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::LoopChanged, uintptr_t(s.data->loopStart),
                             s.data->loopEnd - s.data->loopStart);
    host().notifyInstrWindow(InstrWindow::InstrumentList, InstrMsg::ParamsChanged, 0, intptr_t(instr));
}

// 0x438560: keepEnd moves only the start; otherwise the loop keeps its
// length, its end clipped to the sample (setRange refuses invalid ranges).
void Song::setSampleLoopStart(unsigned instr, int start, bool keepEnd)
{
    Sample* s = loopSample(*this, instr);
    if (!s)
        return;
    const int32_t oldEnd = s->data->loopEnd;
    if (keepEnd) {
        s->detach();
        s->data->setRange(start, oldEnd);
    } else {
        int32_t end = start + oldEnd - s->data->loopStart;
        if (end > s->data->length)
            end = s->data->length;
        s->detach();
        s->data->setRange(start, end);
    }
    loopChanged(*s, instr);
}

// 0x438690
void Song::setSampleLoopLength(unsigned instr, int len)
{
    Sample* s = loopSample(*this, instr);
    if (!s)
        return;
    const int32_t start = s->data->loopStart;
    s->detach();
    s->data->setRange(start, start + len);
    loopChanged(*s, instr);
}

// 0x4387A0: only for a slot with a type or a sample.
void Song::setSampleLoop(unsigned instr, int start, int len, bool enabled)
{
    if (instr >= unsigned(MaxInstruments))
        return;   // MED reads past the array
    if (instruments[instr].type == InstrumentType::Sample && !samples[instr])
        return;
    Sample* s = loopSample(*this, instr);
    if (!s)
        return;
    s->detach();
    s->data->setRange(start, start + len);
    s->detach();
    s->data->setLoopOn(enabled);
    loopChanged(*s, instr);
}

// 0x453270 (symbols: opOnCurrentInstr)
void Song::setCurrentSampleLoopStart(int start, bool keepEnd)
{
    setSampleLoopStart(unsigned(curInstrument), start, keepEnd);
}

// 0x453290 (symbols: opOnCurrentInstr2)
void Song::setCurrentSampleLoopLength(int len)
{
    setSampleLoopLength(unsigned(curInstrument), len);
}

// 0x441380
void Song::deleteInstrument(int idx)
{
    removeInstrumentSample(idx);
    instruments[size_t(idx)].clear();
    refreshAllInstruments();
}

// 0x4413B0: asks once (Yes/No, string 392, caption 284); No leaves
// everything as it was.
void Song::removeUnusedInstruments(bool ask)
{
    ScanInstrsUsed scan;
    scan.scan(*this);
    bool confirmed = !ask;
    bool removed = false;
    for (int i = 0; i < MaxInstruments; ++i) {
        if (scan.used[size_t(i)])
            continue;
        if (slotEmpty(*this, size_t(i)))
            continue;
        if (!confirmed) {
            if (host().messageBox(loadStr(392), loadStr(284), MsgBoxButtons::YesNo) == MsgBoxResult::No)
                return;
        }
        confirmed = true;
        removeInstrumentSample(i);
        instruments[size_t(i)].clear();
        removed = true;
    }
    if (removed)
        refreshAllInstruments();
}

// 0x4414A0: every used slot 1..62 moves to the lowest free slot below it.
// MED's Instrument::operator= copies the index, so a moved instrument keeps
// its old slot number in `index` (kept as MED does it). The moved-to slot is
// not marked used.
void Song::compactInstruments()
{
    ScanInstrsUsed scan;
    scan.scan(*this);
    std::array<int32_t, MaxInstruments> map{};
    for (uint32_t i = 1; i < uint32_t(MaxInstruments); ++i) {
        if (!(scan.used[i] || instruments[i].type != InstrumentType::Sample || samples[i]))
            continue;
        map[i] = int32_t(i);
        for (uint32_t j = 0; j < i; ++j) {
            if (!scan.used[j] && slotEmpty(*this, j)) {
                samples[j] = std::move(samples[i]);
                map[i] = int32_t(j);
                instruments[j] = instruments[i];
                instruments[i].clear();
                scan.used[i] = false;
                break;
            }
        }
    }
    ScanMapInstruments remap(map.data());
    remap.scan(*this);
    refreshAllInstruments();
}

// 0x43F1A0
void Song::setCurrentSubSong(int index)
{
    host().clearSelection();
    if (Player* p = app().player.get())
        p->stop();
    uint32_t v = index < 0 ? 0u : uint32_t(index);
    const uint32_t n = uint32_t(subSongs.size());
    if (n - 1 < v)
        v = n - 1;
    curSubSongIndex = int32_t(v);
    curSubSong = v < n ? subSongs[v].get() : nullptr;
    refreshAllInstruments();
    host().notify(MainMsg::SongChanged);
    host().refreshControl(1333);
}

// 0x4423D0 (loc_; Armadillo nanomites replace its branches, reconstructed
// from the code between them): find ss, remove it, keep the current index
// on the same sub-song (or reselect when the current one went), delete it.
void Song::deleteSubSong(SubSong* ss)
{
    uint32_t idx = 0;
    while (idx < subSongs.size() && subSongs[idx].get() != ss)
        ++idx;
    if (idx >= subSongs.size())
        return;
    std::unique_ptr<SubSong> gone = std::move(subSongs[idx]);
    subSongs.erase(subSongs.begin() + std::ptrdiff_t(idx));
    const uint32_t cur = uint32_t(curSubSongIndex);
    if (idx < cur) {
        const uint32_t c = cur - 1;
        curSubSongIndex = int32_t(c);
        curSubSong = c < subSongs.size() ? subSongs[c].get() : nullptr;
    } else if (idx == cur) {
        setCurrentSubSong(int(cur));
    }
    gone.reset();
    host().refreshControl(1333);
    host().notify(MainMsg::StatusRefresh);
}

// 0x4424D0 (symbols: selectSubSongByIndex)
void Song::deleteSubSongByIndex(unsigned idx)
{
    deleteSubSong(idx < subSongs.size() ? subSongs[idx].get() : nullptr);
}

// 0x4421E0
void Song::insertSubSong(unsigned idx, bool empty)
{
    auto ss = std::make_unique<SubSong>(empty);
    SubSong* p = ss.get();
    subSongs.insert(subSongs.begin() + std::ptrdiff_t(std::min<size_t>(idx, subSongs.size())), std::move(ss));
    if (curSubSong) {
        if (idx <= uint32_t(curSubSongIndex))
            ++curSubSongIndex;
    } else {
        curSubSong = p;
    }
    host().refreshControl(1333);
    host().notify(MainMsg::StatusRefresh);
}

// 0x4422C0
void Song::appendSubSong(bool empty)
{
    subSongs.push_back(std::make_unique<SubSong>(empty));
    if (!curSubSong)
        curSubSong = subSongs.back().get();
    host().refreshControl(1333);
    host().notify(MainMsg::StatusRefresh);
}

// 0x442890: the current sub-song is replaced by src's first one; src's
// instruments that it uses (or that have a type) are matched against this
// song's (Instrument::operator==, then the sample by pointer or by
// is16Bit + data), else moved into a free slot not used by the remaining
// sub-songs. Out of slots: string 525 once, and the rest is not mapped.
void Song::mergeSubSongFromSong(std::unique_ptr<Song> src)
{
    const uint32_t cur = uint32_t(curSubSongIndex);
    if (cur < subSongs.size() && subSongs[cur])
        subSongs.erase(subSongs.begin() + std::ptrdiff_t(cur));

    ScanInstrsUsed usedHere;
    usedHere.scan(*this);

    std::unique_ptr<SubSong> ss;
    if (!src->subSongs.empty()) {
        ss = std::move(src->subSongs.front());
        src->subSongs.erase(src->subSongs.begin());
    }
    SubSong* ssp = ss.get();
    subSongs.insert(subSongs.begin() + std::ptrdiff_t(std::min<size_t>(cur, subSongs.size())), std::move(ss));
    curSubSong = ssp;

    ScanInstrsUsed usedThere;
    if (ssp)
        usedThere.scan(*ssp);
    std::array<int32_t, MaxInstruments> map{};
    OM_Error_Multi errors;
    for (size_t i = 0; i < size_t(MaxInstruments); ++i) {
        const InstrumentType t = src->instruments[i].type;
        if (t == InstrumentType::Synth || t == InstrumentType::Midi || t == InstrumentType::HighLife ||
            t == InstrumentType::Vst)
            usedThere.used[i] = true;
    }

    bool full = false;
    for (size_t i = 0; i < size_t(MaxInstruments) && !full; ++i) {
        if (!usedThere.used[i])
            continue;
        const Instrument& srcIns = src->instruments[i];
        const Sample* srcSmp = src->samples[i].get();
        bool matched = false;
        for (size_t j = 0; j < size_t(MaxInstruments); ++j) {
            if (!(instruments[j] == srcIns))
                continue;
            const Sample* mine = samples[j].get();
            if ((srcSmp != nullptr) != (mine != nullptr))
                continue;
            if (!srcSmp || mine == srcSmp ||
                (mine->is16Bit == srcSmp->is16Bit && *mine->data == *srcSmp->data)) {
                map[i] = int32_t(j);
                matched = true;
                break;
            }
        }
        if (matched)
            continue;
        size_t j = 0;
        while (j < size_t(MaxInstruments) && !(slotEmpty(*this, j) && !usedHere.used[j]))
            ++j;
        if (j >= size_t(MaxInstruments)) {
            const std::string msg = loadStr(525);
            if (std::find(errors.messages.begin(), errors.messages.end(), msg) == errors.messages.end())
                errors.messages.push_back(msg);
            full = true;
            break;
        }
        map[i] = int32_t(j);
        samples[j] = std::move(src->samples[i]);
        instruments[j] = srcIns;
    }

    if (ssp) {
        ScanMapInstruments remap(map.data());
        remap.scan(*ssp);
    }
    src.reset();
    refreshAllInstruments();
    if (errors.showsMessage())
        host().messageBox(errors.message(), loadStr(errors.captionId()));
}

// 0x440E80
int Song::getTotalLines() const
{
    int total = 0;
    for (const auto& ss : subSongs)
        total += int(ss->getTotalLines());
    return total;
}

// 0x440F00: walks every sub-song, section and entry, adding block lengths,
// until it meets an entry that is its own sub-song's position (section and
// playseq position); then that sub-song's line is added. The sum runs over
// the sub-songs before it too (MED's).
int Song::getCurrentAbsoluteLine() const
{
    int total = 0;
    for (const auto& ssp : subSongs) {
        SubSong& ss = *ssp;
        for (uint32_t s = 0; s < ss.sections.size(); ++s) {
            const uint32_t psi = uint32_t(ss.sections[s]);
            const PlaySeq* ps = psi < ss.playSeqs.size() ? ss.playSeqs[psi].get() : nullptr;
            if (!ps)
                continue;
            for (uint32_t e = 0; e < ps->entries.size(); ++e) {
                const uint32_t b = uint32_t(ps->entries[e]->value);
                int32_t secPos, psPos;
                {
                    std::lock_guard<std::recursive_mutex> g(ss.position.lock);
                    secPos = ss.position.sectionPos;
                    psPos = ss.position.playSeqPos;
                }
                if (uint32_t(secPos) == s && e == uint32_t(psPos)) {
                    std::lock_guard<std::recursive_mutex> g(ss.position.lock);
                    return ss.position.line + total;
                }
                if (b < ss.blocks.size())
                    total += ss.blocks[b]->numLines;
            }
        }
    }
    return total;
}

// 0x4410A0: the sub-song in which the running sum passes `line` gets its
// position set there (the current sub-song is not changed).
void Song::setCurrentAbsoluteLine(int line)
{
    int total = 0;
    for (const auto& ssp : subSongs) {
        SubSong& ss = *ssp;
        for (uint32_t s = 0; s < ss.sections.size(); ++s) {
            const uint32_t psi = uint32_t(ss.sections[s]);
            const PlaySeq* ps = psi < ss.playSeqs.size() ? ss.playSeqs[psi].get() : nullptr;
            if (!ps)
                continue;
            for (uint32_t e = 0; e < ps->entries.size(); ++e) {
                const uint32_t b = uint32_t(ps->entries[e]->value);
                const int lines = b < ss.blocks.size() ? ss.blocks[b]->numLines : 0;
                total += lines;
                if (total > line) {
                    PlayPosition tmp;
                    tmp = ss.position;
                    tmp.set(int(s), int(psi), int(e), int(b), line + lines - total);
                    ss.position = tmp;
                    return;
                }
            }
        }
    }
}

// 0x441B40: (60000000 / (LPB * tempo)) * lines per sub-song, int arithmetic.
int Song::getDurationMicros() const
{
    uint32_t total = 0;
    for (const auto& ss : subSongs) {
        const int perLine = 60000000 / (int(ss->tempo.linesPerBeat) * int(ss->tempo.tempo));
        total += uint32_t(perLine) * ss->getTotalLines();
    }
    return int(total);
}

// 0x46F7F0 (symbols: Song::findInstrForMidiChannel)
unsigned findInstrumentForMidiChannel(uint8_t ch)
{
    const Song* song = app().curSong.get();
    if (!song)
        return 0;
    const unsigned cur = unsigned(song->curInstrument);
    const int32_t curCh = song->instruments[cur].midiInChannel;
    if (curCh == ch)
        return cur;
    for (unsigned i = 0; i < unsigned(MaxInstruments); ++i) {
        if (song->instruments[i].midiInChannel == ch)
            return i;
    }
    if (!curCh)
        return cur;
    for (unsigned i = 0; i < unsigned(MaxInstruments); ++i) {
        if (song->instruments[i].midiInChannel == 0)
            return i;
    }
    return cur;
}

} // namespace med
