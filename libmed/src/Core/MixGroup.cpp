// Mix groups and the per-sub-song group list (med/MixGroup.h).
#include "med/MixGroup.h"

#include "med/Host.h"
#include "med/MixGroupFX.h"
#include "med/PlayerSuspender.h"

#include "MixMath.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace med {

namespace {

// DialogManager::refreshControls(g_mixGroupCtrlIds) (0x451F50).
void refreshMixGroupControls()
{
    for (int id : g_mixGroupCtrlIds)
        host().refreshControl(id);
}

// MixGroupDlg::fillGroupList (0x45E780, ui.dialogs): the dialog refills
// its group list box (0x506 = control 1286).
void refreshGroupList()
{
    host().refreshControl(1286);
}

// strncpy(name, s, 79); name[79] = 0.
std::string groupName(const std::string& s)
{
    std::string n(s.c_str());
    if (n.size() > 79)
        n.resize(79);
    return n;
}

} // namespace

// ---------------------------------------------------------------------------
// MixGroup

// 0x45CC00
MixGroup::MixGroup()
{
    fx = std::make_unique<MixGroupFX>(this);
    q = 0.707;
    filterOn = false;
    filterType = 0;
    cutoff = 22050;
    resonance = 0;
}

// MED had no destructor: the group list's deleter freed fx, then the group.
MixGroup::~MixGroup() = default;

// 0x45A3D0
void MixGroup::resetFilter()
{
    q = 0.707;
    filterOn = false;
    filterType = 0;
    cutoff = 22050;
    resonance = 0;
}

// 0x45A450: MED malloc'ed samples + 20 words with 0xAA guard bytes round
// them (a debug canary, dropped) and leaked the previous buffer.
void MixGroup::allocMixBuffer(int samples)
{
    mixBuf.assign(size_t(std::max(samples, 0)), 0);
    debugTrace("Allocated mix buffer at %p\n", static_cast<void*>(mixBuf.data()));
}

// 0x45A580
void MixGroup::setupEcho(bool stereo_, int sampleRate_)
{
    if (effectType != 0) {
        echoLen = sampleRate_ * int32_t(delayMs) / 1000;
        int32_t size = echoLen * (stereo_ ? 2 : 1);
        if (size_t(uint32_t(size)) != echoBuf.size()) {
            echoBuf.assign(size_t(uint32_t(size)), 0);
            echoBufValid = true;
        }
        std::fill(echoBuf.begin(), echoBuf.end(), 0);
        stereo = stereo_;
        echoPos = 0;
    } else {
        stereo = stereo_;
    }
}

// 0x45A660: a null name (MED) leaves the old one.
void MixGroup::setName(const std::string& n)
{
    name = groupName(n);
}

// 0x45A690
void MixGroup::setEchoType(int type)
{
    PlayerSuspender suspend;
    effectType = type;
    host().refreshControl(1292);
    host().refreshControl(1293);
    host().refreshControl(1295);
}

// 0x45A740: bilinear-transform biquad. The cutoff is clamped (and stored)
// below Nyquist - 50 Hz in unsigned arithmetic, as MED.
void MixGroup::updateFilterCoeffs()
{
    uint32_t rate = uint32_t(sampleRate);
    uint32_t fc = (rate >> 1) - 50;
    if (uint32_t(cutoff) < fc)
        fc = uint32_t(cutoff);
    cutoff = int32_t(fc);

    double k = std::tan(double(fc) * 3.14159265358979 / double(rate));
    double k2 = k * k;
    double kq = k / q;
    double norm = 1.0 / ((kq + k2) + 1.0);
    coeffs[3] = -((k2 * 2.0 - 2.0) * norm);        // +160
    coeffs[4] = -(((1.0 - kq) + k2) * norm);       // +168
    if (filterType == 0) {
        double b = k2 * norm;
        coeffs[2] = b;                             // +152
        coeffs[0] = b;                             // +136
        coeffs[1] = b * 2.0;                       // +144
    } else if (filterType == 1) {
        coeffs[2] = norm;
        coeffs[0] = norm;
        coeffs[1] = norm * -2.0;
    }
    filterDirty = false;
    // MED: PostMessage(main, 0x810C, 0, 1314).
    host().refreshControl(1314);
}

// 0x45A850
void MixGroup::setResonance(unsigned v)
{
    filterDirty = true;
    resonance = int32_t(v);
    q = double(v) * 0.001221001221001221 + 0.707;
}

// 0x45CFD0
void MixGroup::applyEffect(int32_t* buf, unsigned frames)
{
    using mixmath::sar;
    using mixmath::wadd;
    using mixmath::wsub;

    if (effectType != 0 && echoBufValid) {
        int32_t* ring = echoBuf.data();
        uint32_t pos = uint32_t(echoPos);
        uint32_t done = 0;
        int level = int8_t(echoLevel);
        // Each pass handles the frames up to the ring's end. A zero-length
        // ring would make MED loop for ever here: stop instead.
        auto pass = [&](auto&& body) {
            while (done < frames) {
                uint32_t len = uint32_t(echoLen);
                if (pos >= len)
                    pos = 0;
                uint32_t n = std::min(frames - done, len - pos);
                if (n == 0)
                    break;
                body(pos, done, n);
                done += n;
                pos += n;
            }
        };
        if (stereo) {
            switch (effectType) {
            case int(MixEffect::Echo):
                pass([&](uint32_t p, uint32_t d, uint32_t n) {
                    int32_t* r = ring + 2 * p;
                    int32_t* o = buf + 2 * d;
                    for (uint32_t i = 0; i < n; ++i, r += 2, o += 2) {
                        o[0] = wadd(o[0], sar(r[0], level));
                        o[1] = wadd(o[1], sar(r[1], level));
                        r[0] = o[0];
                        r[1] = o[1];
                    }
                });
                break;
            case int(MixEffect::CrossEcho):
                pass([&](uint32_t p, uint32_t d, uint32_t n) {
                    int32_t* r = ring + 2 * p;
                    int32_t* o = buf + 2 * d;
                    for (uint32_t i = 0; i < n; ++i, r += 2, o += 2) {
                        o[1] = wadd(o[1], sar(r[0], level));
                        o[0] = wadd(o[0], sar(r[1], level));
                        r[0] = o[0];
                        r[1] = o[1];
                    }
                });
                break;
            case int(MixEffect::Reverb):
                fx->processReverb(buf, frames);
                break;
            case int(MixEffect::VstChain):
                fx->processPlugins(buf, int(frames));
                break;
            default:
                break;
            }
        } else {
            pass([&](uint32_t p, uint32_t d, uint32_t n) {
                int32_t* r = ring + p;
                int32_t* o = buf + d;
                for (uint32_t i = 0; i < n; ++i, ++r, ++o) {
                    *o = wadd(*o, sar(*r, level));
                    *r = *o;
                }
            });
        }
        echoPos = int32_t(pos);
    }

    // Stereo separation: positive narrows (each side loses the other >> (5 -
    // sep)), negative widens; both from the original left sample.
    int8_t sep = stereoSep;
    if (sep > 0 && stereo) {
        int shift = 5 - sep;
        int32_t* o = buf;
        for (unsigned i = 0; i < frames; ++i, o += 2) {
            int32_t l = o[0], r = o[1];
            o[0] = wsub(l, sar(r, shift));
            o[1] = wsub(r, sar(l, shift));
        }
    }
    if (sep < 0 && stereo) {
        int shift = sep + 5;
        int32_t* o = buf;
        for (unsigned i = 0; i < frames; ++i, o += 2) {
            int32_t l = o[0], r = o[1];
            o[0] = wadd(l, sar(r, shift));
            o[1] = wadd(r, sar(l, shift));
        }
    }
}

// ---------------------------------------------------------------------------
// MixGroupList

// 0x45D5F0
MixGroupList::MixGroupList()
{
    curGroup = 0;
    bufBytes = 0;
    bufSamples = 0;
    stereo = false;
    trackGroup.fill(0);
    trackMixBuf.fill(nullptr);
    addGroup(loadStr(469));
}

// 0x43D660
MixGroupList::~MixGroupList()
{
    releaseBuffers();
}

// 0x45AD10
void MixGroupList::setTrackGroup(int track, unsigned group_)
{
    uint8_t g = uint8_t(group_);
    if (group_ >= groups.size())
        g = 0;
    trackGroup[size_t(track)] = g;
    // MED: SendMessage(main, 0x810D, track, 0).
    host().notify(MainMsg::TrackHeader, uintptr_t(track), 0);
}

// 0x45AD50
void MixGroupList::setCurrentGroup(unsigned idx)
{
    uint32_t last = uint32_t(groups.size()) - 1;
    curGroup = int32_t(idx < last ? idx : last);
    refreshMixGroupControls();
}

// 0x45B4E0
std::unique_ptr<MixGroup> MixGroupList::detachGroup(unsigned idx)
{
    if (int(idx) >= int(groups.size()))
        return nullptr;
    std::unique_ptr<MixGroup> g = std::move(groups[idx]);
    groups.erase(groups.begin() + idx);
    return g;
}

// 0x45B680
void MixGroupList::removeGroup(unsigned idx)
{
    PlayerSuspender suspend;
    detachGroup(idx);   // deleted here (MED: the group list dialog's deleter)
    refreshGroupList();
    for (uint8_t& g : trackGroup) {
        if (g == idx)
            g = 0;
        else if (g > idx)
            --g;
    }
    uint32_t cur = uint32_t(curGroup);
    if (cur > idx)
        --cur;
    uint32_t last = uint32_t(groups.size()) - 1;
    if (cur >= last)
        cur = last;
    curGroup = int32_t(cur);
    refreshMixGroupControls();
}

// 0x45CA00
void MixGroupList::prepare(bool stereo_, int sampleRate, int frames)
{
    int32_t samples = frames * (stereo_ ? 2 : 1);
    for (auto& gp : groups) {
        MixGroup* g = gp.get();
        bufSamples = samples;
        bufBytes = 4 * samples;
        stereo = stereo_;
        g->allocMixBuffer(samples);
        g->setupEcho(stereo_, sampleRate);
        g->yHist.fill(0.0);
        g->xHist.fill(0);
        g->sampleRate = sampleRate;
    }
}

// 0x45CB50
void MixGroupList::releaseBuffers()
{
    for (unsigned i = 0; i < groups.size(); ++i) {
        debugTrace("Deleting group %d\n", int(i));
        MixGroup* g = groups[i].get();
        g->fx->forEachPluginRelease();
        if (!g->echoBuf.empty()) {
            g->echoBuf = std::vector<int32_t>();
            g->echoBufValid = false;
        }
        if (!g->mixBuf.empty())
            debugTrace("Deleting mix buffer at %p\n", static_cast<void*>(g->mixBuf.data()));
        g->mixBuf = std::vector<int32_t>();
        g->mixWritePtr = nullptr;
    }
}

// 0x45CD30: bytes is the render block's size; MED cleared that much of
// every buffer (sized by prepare for the largest block, plus 80 bytes of
// guard slack). A block larger than the buffers overran them in MED; here
// they grow first (before the track pointers are taken).
void MixGroupList::beginMix(int bytes)
{
    size_t samples = size_t(uint32_t(bytes)) / sizeof(int32_t);
    for (auto& gp : groups) {
        if (gp->mixBuf.size() < samples)
            gp->mixBuf.resize(samples, 0);
    }
    for (size_t t = 0; t < trackMixBuf.size(); ++t) {
        unsigned g = trackGroup[t];
        if (g >= groups.size())
            g = 0;
        MixGroup* grp = groups.empty() ? nullptr : groups[g].get();
        trackMixBuf[t] = grp ? grp->mixBuf.data() : nullptr;
    }
    for (auto& gp : groups) {
        MixGroup* g = gp.get();
        if (samples)
            std::memset(g->mixBuf.data(), 0, samples * sizeof(int32_t));
        g->mixWritePtr = g->mixBuf.data();
    }
}

namespace {

// The hand-written x87 biquad of 0x45CDD0 over one channel: n samples at
// stride `stride` from p. Coefficients stay on the FPU stack; the history
// is read and written through memory each sample, in this order:
//   acc = y2 * a2 + y1 * a1; y2 = y1; acc += x2 * b2; x2 = x1;
//   acc += x1 * b1; x1 = x0; acc += x0 * b0; y1 = acc; x0 = fistp(acc)
// fistp rounds to nearest (the FPU default), unlike the mixer's _ftol.
void biquad(int32_t* p, int n, int stride, const std::array<double, 5>& c,
            int32_t& x1, int32_t& x2, double& y1, double& y2)
{
    const double b0 = c[0], b1 = c[1], b2 = c[2], a1 = c[3], a2 = c[4];
    do {
        double acc = y2 * a2;
        y2 = y1;
        acc = acc + y1 * a1;
        acc = acc + double(x2) * b2;
        x2 = x1;
        acc = acc + double(x1) * b1;
        int32_t x0 = *p;
        x1 = x0;
        acc = acc + double(x0) * b0;
        y1 = acc;
        *p = mixmath::fistRound(acc);
        p += stride;
    } while (--n);
}

} // namespace

// 0x45CDD0 (hand-written x87; from the disassembly)
void MixGroupList::applyFilters(int frames)
{
    for (auto& gp : groups) {
        MixGroup* g = gp.get();
        if (!g->filterOn)
            continue;
        if (g->filterDirty)
            g->updateFilterCoeffs();
        if (!g->filterOn)
            continue;
        // MED's loops are do-while: 0 frames would run 2^32 times.
        if (frames <= 0)
            continue;
        if (g->stereo) {
            biquad(g->mixWritePtr, frames, 2, g->coeffs, g->xHist[0], g->xHist[1], g->yHist[0], g->yHist[1]);
            biquad(g->mixWritePtr + 1, frames, 2, g->coeffs, g->xHist[2], g->xHist[3], g->yHist[2], g->yHist[3]);
            g->mixWritePtr += 2 * frames;
        } else {
            biquad(g->mixWritePtr, frames, 1, g->coeffs, g->xHist[0], g->xHist[1], g->yHist[0], g->yHist[1]);
            g->mixWritePtr += frames;
        }
    }
}

// 0x45D2A0
void MixGroupList::insertGroup(unsigned idx, const std::string& n)
{
    debugTrace("Inserting group\n");
    PlayerSuspender suspend;
    auto g = std::make_unique<MixGroup>();
    MixGroup* raw = g.get();
    groups.insert(groups.begin() + std::min<size_t>(idx, groups.size()), std::move(g));
    raw->name = groupName(n);
    for (uint8_t& t : trackGroup) {
        if (t >= idx)
            ++t;
    }
    refreshGroupList();
    uint32_t last = uint32_t(groups.size()) - 1;
    curGroup = int32_t(idx < last ? idx : last);
    refreshMixGroupControls();
}

// 0x45D3F0
void MixGroupList::addGroup(const std::string& n)
{
    debugTrace("Adding group\n");
    PlayerSuspender suspend;
    auto g = std::make_unique<MixGroup>();
    g->name = groupName(n);
    groups.push_back(std::move(g));
    refreshGroupList();
    curGroup = int32_t(groups.size()) - 1;
    refreshMixGroupControls();
}

// 0x45D4F0: group 0 (the master) is copied raw; every other group gets its
// effect and is summed in; the master's effect then runs on the sum.
void MixGroupList::mixDown(int32_t* out, unsigned frames)
{
    unsigned samples = stereo ? 2 * frames : frames;
    for (unsigned i = 0; i < groups.size(); ++i) {
        MixGroup* g = group(i);
        int32_t* src = g->mixBuf.data();
        if (i) {
            g->applyEffect(src, frames);
            for (unsigned k = 0; k < samples; ++k)
                out[k] = mixmath::wadd(out[k], src[k]);
        } else {
            std::memcpy(out, src, 4 * size_t(samples));
        }
    }
    group(0)->applyEffect(out, frames);
}

} // namespace med
