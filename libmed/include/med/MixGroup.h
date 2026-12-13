// Mix groups: every track of a sub-song mixes into one group's buffer
// (MixGroupList::trackGroup); each group applies its filter (biquad low /
// high pass) and effect (echo, cross echo, reverb, VST chain), then the
// groups are summed into the output and group 0 (the master, named by
// language string 469) applies its effect to the sum.
//
// MixGroupList is embedded in SubSong (+5524, Song.h's
// SubSong::mixGroups); Mixer::groups (+75612) points at the playing
// sub-song's list. Mixer::fillBuffer drives beginMix / applyFilters /
// mixDown; MixGroupList::prepare sizes the buffers for a block.
//
// UI coupling, as libmed does it (med/Host.h):
//   DialogManager::refreshControl(id)  -> host().refreshControl(id)
//   refreshControls(g_mixGroupCtrlIds) -> host().refreshControl for each id
//   MixGroupDlg::fillGroupList (0x45E780, ui.dialogs) -> host().refreshControl(1286)
//   SendMessage(main, 0x810D, track)   -> host().notify(MainMsg::TrackHeader, track)
//   PostMessage(main, 0x810C, 0, 1314) -> host().refreshControl(1314)
//   PlayerSuspender (core.player, med/Player.h) as in MED.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace med {

class MixGroupFX;   // med/MixGroupFX.h

// Mix group dialog controls refreshed after a group change (0xD52D20,
// 0-terminated in MED).
inline constexpr int g_mixGroupCtrlIds[] = {1286, 1290, 1291, 1292, 1293, 1295,
                                            1296, 1287, 1289, 1314, 1313};

enum class MixEffect : int32_t {
    None = 0,
    Echo = 1,        // mono or stereo echo
    CrossEcho = 2,   // ping-pong echo
    Reverb = 3,      // MixGroupFX::processReverb (Freeverb)
    VstChain = 4,    // MixGroupFX::processPlugins
};

// 248 bytes.
class MixGroup {
public:
    // 0x45CC00: echo level shift 2, delay 300 ms, fx = new MixGroupFX(this),
    // filter off, Q 0.707, cutoff 22050.
    MixGroup();
    // Out of line (MixGroupFX is incomplete here); MED had no destructor of
    // its own: the deleter (0x45E780's caller) freed fx then the group.
    ~MixGroup();
    MixGroup(const MixGroup&) = delete;
    MixGroup& operator=(const MixGroup&) = delete;

    // 0x45A300 (getByte88)
    uint8_t getEchoLevel() const { return echoLevel; }
    // 0x45A310 (getWord90)
    uint16_t getDelayMs() const { return delayMs; }
    // 0x45A3D0: Q 0.707, filter off, low pass, cutoff 22050, resonance 0.
    void resetFilter();
    // 0x45A450: mixBuf of `samples` int32 (frames * channels; MED's 0xAA
    // guard words dropped).
    void allocMixBuffer(int samples);
    // 0x45A580: echo on (+84 != 0): delay line of
    // rate * delayMs / 1000 (* 2 stereo) int32, reallocated if the size
    // changed, zeroed, echoPos = 0. Stores the stereo flag either way.
    void setupEcho(bool stereo, int sampleRate);
    // 0x45A660: name, at most 79 chars.
    void setName(const std::string& name);
    // 0x45A690 (setField84): under PlayerSuspender sets the effect type,
    // refreshes controls 1292, 1293, 1295.
    void setEchoType(int type);
    // 0x45A740: cutoff = min(cutoff, rate / 2 - 50); bilinear biquad
    // (tan(pi * fc / fs), Q) low pass (type 0) or high pass (type 1) in x87
    // long double, stored as double; clears filterDirty; refreshes control
    // 1314 (MED posted 0x810C).
    void updateFilterCoeffs();
    // 0x45A850: resonance = v; Q = v / 819 (0.001221001221) + 0.707; dirty.
    void setResonance(unsigned v);
    // 0x45CFD0: the group effect on buf (frames frames, interleaved when
    // stereo), only when a delay line is allocated: stereo 1 echo, 2 cross
    // echo (delay ring echoBuf / echoPos / echoLen, feedback >> echoLevel),
    // 3 reverb, 4 VST chain; mono: echo for every effect type (as MED).
    // Then the stereo separation (stereoSep, stereo only).
    void applyEffect(int32_t* buf, unsigned frames);
    // 0x45D680 (setByte88)
    void setEchoLevel(uint8_t v) { echoLevel = v; }
    // 0x45D690
    void setDelayMs(uint16_t v) { delayMs = v; }
    // 0x45D6A0 (setStereoSep)
    void setStereoSeparation(int8_t v) { stereoSep = v; }
    // 0x45D6B0
    int getEffectType() const { return effectType; }
    // 0x45D6C0 (getStereoSep)
    int8_t getStereoSeparation() const { return stereoSep; }
    // 0x45D6D0
    int getCutoff() const { return cutoff; }
    // 0x45D6E0
    int getResonance() const { return resonance; }
    // 0x45D6F0 (filterEnabled)
    bool isFilterEnabled() const { return filterOn; }
    // 0x45D700: 0 low pass, 1 high pass.
    int getFilterType() const { return filterType; }

    std::unique_ptr<MixGroupFX> fx;              // +0
    std::string name;                            // +4 char[80]
    int32_t effectType = 0;                      // +84 MixEffect
    uint8_t echoLevel = 2;                       // +88 echo feedback / reverb wet: >> level
    uint16_t delayMs = 300;                      // +90 echo delay; reverb room size
    int8_t stereoSep = 0;                        // +92 -4..4
    bool stereo = false;                         // +93
    std::vector<int32_t> echoBuf;                // +96 delay line (+108 echoAlloc = its size)
    // MED's +96 != null. applyEffect runs only with a delay line allocated;
    // a size change to 0 still left a (zero-byte) allocation, a first size
    // of 0 none, and releaseBuffers frees only a nonzero one.
    bool echoBufValid = false;
    int32_t echoPos = 0;                         // +100
    int32_t echoLen = 0;                         // +104 delay in frames
    std::vector<int32_t> mixBuf;                 // +112 (+116 mixBufFrames = its size)
    int32_t* mixWritePtr = nullptr;              // +120 filter progress inside mixBuf
    bool filterOn = false;                       // +124
    bool filterDirty = false;                    // +125
    int32_t filterType = 0;                      // +128 0 LP, 1 HP
    std::array<double, 5> coeffs{};              // +136 b0, b1, b2, -a1 (+160), -a2 (+168)
    std::array<int32_t, 4> xHist{};              // +176 input history (L x1 x2, R x1 x2; per applyFilters)
    std::array<double, 4> yHist{};               // +192 output history
    int32_t cutoff = 22050;                      // +224 Hz
    int32_t sampleRate = 0;                      // +228
    double q = 0.707;                            // +232
    int32_t resonance = 0;                       // +240 raw dialog value
};

// 360 bytes, SubSong+5524.
class MixGroupList {
public:
    // 0x45D5F0: no tracks assigned, adds the master group (string 469).
    MixGroupList();
    // 0x43D660 (symbols: UndoBuffer::~UndoBuffer, core.ops): releaseBuffers,
    // then the groups are deleted.
    ~MixGroupList();
    MixGroupList(const MixGroupList&) = delete;
    MixGroupList& operator=(const MixGroupList&) = delete;

    int count() const { return int(groups.size()); }
    // PtrVector::getOrNull (0x455990, util): the group or null.
    MixGroup* group(unsigned idx) const { return idx < groups.size() ? groups[idx].get() : nullptr; }

    // 0x45AD10: trackGroup[track] = group (0 if out of range); notifies
    // MainMsg::TrackHeader(track) (MED: SendMessage 0x810D).
    void setTrackGroup(int track, unsigned group);
    // 0x45AD50: curGroup = min(idx, count - 1); refreshes g_mixGroupCtrlIds.
    void setCurrentGroup(unsigned idx);
    // 0x45B4E0 (detach): removes the group at idx and hands it over (null
    // if out of range).
    std::unique_ptr<MixGroup> detachGroup(unsigned idx);
    // 0x45B680: under PlayerSuspender: detach and delete idx; tracks of idx
    // go to group 0, higher indices shift down; fixes curGroup; refreshes.
    void removeGroup(unsigned idx);
    // 0x45CA00: per group: bufSamples = frames * (stereo ? 2 : 1),
    // bufBytes = 4 * bufSamples, allocMixBuffer(bufSamples),
    // setupEcho(stereo, rate), filter history cleared, group rate = rate.
    void prepare(bool stereo, int sampleRate, int frames);
    // 0x45CB50: per group: plugins' release call (fx->forEachPluginRelease),
    // frees the echo and mix buffers.
    void releaseBuffers();
    // 0x45CD30: trackMixBuf[t] = mixBuf of trackGroup[t] (group 0 if out of
    // range); every group's mixBuf zeroed (bytes) and mixWritePtr reset.
    void beginMix(int bytes);
    // 0x45CDD0: for groups with the filter on: updateFilterCoeffs if dirty,
    // the biquad (hand-written x87 in MED: port from the disassembly) over
    // the next frames frames from mixWritePtr, L and R (or mono); advances
    // mixWritePtr.
    void applyFilters(int frames);
    // 0x45D2A0: under PlayerSuspender inserts a new group named name at idx,
    // track assignments >= idx shift up, refresh list (1286), current = idx.
    void insertGroup(unsigned idx, const std::string& name);
    // 0x45D3F0: under PlayerSuspender appends a new group, makes it current.
    void addGroup(const std::string& name);
    // 0x45D4F0: out = group 0's buffer; for groups 1..n: applyEffect on the
    // group's buffer, out += it; finally group 0's applyEffect on out.
    void mixDown(int32_t* out, unsigned frames);
    // 0x45D710 (getCurrentIndex)
    int getCurrentGroup() const { return curGroup; }

    std::vector<std::unique_ptr<MixGroup>> groups;   // +0
    std::array<int32_t*, 64> trackMixBuf{};          // +24 per track: its group's mixBuf
    std::array<uint8_t, 64> trackGroup{};            // +280 per track: group index
    int32_t bufBytes = 0;                            // +344
    int32_t bufSamples = 0;                          // +348
    bool stereo = false;                             // +352
    int32_t curGroup = 0;                            // +356
};

} // namespace med
