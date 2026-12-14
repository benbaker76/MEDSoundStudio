// HighLifeInstrument: the adapter over discoDSP HighLife (med/HighLife.h).
//
// The engine is upstream's (third_party/highlife: CHighLife, its voices,
// filters, envelopes, LFOs, effects, parameters), built by
// cmake/HighLifePatch.cmake with the pieces in libmed/src/HighLife. What MED
// changed in its own HighLife build is ported here from MED.exe, over
// CHighLife's (public) members:
//
//  * noteOn / noteOff / allNotesOff (0x416EA0 / 0x4171D0 / 0x4160A0) and the
//    trigger (0x416490): upstream's plug_note_on / plug_note_off /
//    plug_trigger with a tag per voice (MED: the track), so a track's note-off
//    releases the voices that track started;
//  * the render (processInternal 0x417440, block render 0x416850): each
//    voice into the MED mix channel of its tag (MixContext) instead of
//    HighLife's own outputs;
//  * the chunk: MED's older record layout (HighLifeCompat.h), converted to
//    and from upstream's hlf_Program / hlf_Zone / hlf_Wave (save 0x415EB0,
//    load 0x415F50).
#include "med/HighLife.h"

#include "HighLife/HighLifeCompat.h"
#include "MixMath.h"

#include "HighLifeDefines.h"
#include "Highlife.h"
#include "HighLifeEditor.h"
#include "HighLife/HighLifeHost.h"
#include "HighLife/HighLifeWin32.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>

namespace med {

namespace {

using hlcompat::OldProgram;
using hlcompat::OldZone;

static_assert(WAVE_PAD == hlcompat::PadFloats);
static_assert(sizeof(hlf_Zone::name) == sizeof(OldZone::name));
static_assert(sizeof(hlf_Wave::path) == sizeof(OldZone::path));
static_assert(sizeof(hlf_Program::name) == sizeof(OldProgram::name));
static_assert(sizeof(HIGHLIFE_INPUT_STATE) == sizeof(hlcompat::OldInputState));
static_assert(sizeof(RTPAR) == sizeof(hlcompat::OldRtPar));
// The zone parameters from sys_pit_rng to efx_rev_lev are laid out alike in
// both versions and copied as one block.
constexpr size_t ZoneParamBytes = sizeof(OldZone) - offsetof(OldZone, sys_pit_rng);
static_assert(offsetof(hlf_Zone, efx_rev_lev) + sizeof(RTPAR) - offsetof(hlf_Zone, sys_pit_rng) == ZoneParamBytes);

// The byte reader of MED's CMemStreamIn (0x40BB80), bounded: what lies past
// the end reads as zeros (MED read on into whatever followed).
struct ChunkReader {
    const uint8_t* data;
    size_t size;
    size_t pos = 0;

    void read(void* dst, size_t n)
    {
        const size_t have = pos < size ? std::min(n, size - pos) : 0;
        if (have)
            std::memcpy(dst, data + pos, have);
        if (have < n)
            std::memset(static_cast<uint8_t*>(dst) + have, 0, n - have);
        pos += n;
    }
    size_t remaining() const { return pos < size ? size - pos : 0; }
};

template <class T>
void append(std::vector<uint8_t>& out, const T& v)
{
    const auto* p = reinterpret_cast<const uint8_t*>(&v);
    out.insert(out.end(), p, p + sizeof(T));
}

void appendFloats(std::vector<uint8_t>& out, const float* f, size_t n)
{
    const auto* p = reinterpret_cast<const uint8_t*>(f);
    out.insert(out.end(), p, p + n * sizeof(float));
}

} // namespace

// CHighLife with MED's chunk: upstream's getChunk / setChunk are its own
// newer format; MED's (0x40B180 / 0x40BB80) are the adapter's. The editor's
// "Import / Export HighLife Instrument" (.hilife, ins_import / ins_export in
// HighLifeSfz.cpp) call them, so .hilife files are MED's, as they were.
class MedHighLife final : public CHighLife {
public:
    explicit MedHighLife(HighLifeInstrument& owner) : CHighLife(nullptr), owner_(owner) {}
    VstInt32 getChunk(void** data, bool isPreset) override
    {
        chunk_ = owner_.getChunk(isPreset);
        *data = chunk_.data();
        return VstInt32(chunk_.size());
    }
    VstInt32 setChunk(void* data, VstInt32 byteSize, bool isPreset) override
    {
        owner_.setChunk(static_cast<const uint8_t*>(data), byteSize > 0 ? size_t(byteSize) : 0, isPreset);
        gui_refresh();
        return 0;
    }

private:
    HighLifeInstrument& owner_;
    std::vector<uint8_t> chunk_;
};

struct HighLifeInstrument::Impl {
    std::unique_ptr<CHighLife> hl;
    // Voice tag (MED: CHighLifeVoice+72), set by the trigger.
    std::array<int32_t, MAX_POLYPHONY> voiceTag{};
    // Key last started per tag (MED: CHighLife+1046448, 1024 dwords); MED
    // used it for the hosted plugin's note-offs.
    std::array<int32_t, 1024> keyOfTag{};
    std::array<std::vector<float>, 2> out;     // MED: +400 / +424
    MixContext mix;                            // MED: +372..+392
    // The pointer fields of the last loaded chunk, written back on save so a
    // load -> save round trip is byte-identical (MED wrote its heap addresses).
    std::array<uint32_t, NUM_PROGRAMS> rawZonesPtr{};             // HLProgram+36
    std::array<std::vector<uint32_t>, NUM_PROGRAMS> rawDataPtr;   // HLZone+2696 per zone
    // The block render's buffers: the voice output (MED +812856 / +829240),
    // a voice's own output, and where the (unused, see renderBlock) effect
    // sends go.
    std::vector<float> voiceL, voiceR, tmpL, tmpR, sends;
    bool editorOpen = false;

    void trigger(bool legato, int state, int tag);
    void renderBlock(int frames, int frameOffset);
    void saveProgram(int index, std::vector<uint8_t>& out) const;
    void loadProgram(int index, ChunkReader& in);
};

bool HighLifeInstrument::isAvailable()
{
    return true;
}

// 0x40D280 (new CHighLife(audioMaster = 0)): upstream's constructor, plus
// MED's additions: the mix context (stereo, tempo 120), the tag tables, the
// two 0x800-float output vectors, then allNotesOff (0x4160A0).
HighLifeInstrument::HighLifeInstrument()
    : impl_(std::make_unique<Impl>())
{
    Impl& m = *impl_;
    m.hl = std::make_unique<MedHighLife>(*this);
    m.voiceTag.fill(0);
    m.out[0].assign(0x800, 0.0f);
    m.out[1].assign(0x800, 0.0f);
    m.voiceL.assign(MAX_BUFFER_SIZE, 0.0f);
    m.voiceR.assign(MAX_BUFFER_SIZE, 0.0f);
    m.tmpL.assign(MAX_BUFFER_SIZE, 0.0f);
    m.tmpR.assign(MAX_BUFFER_SIZE, 0.0f);
    m.sends.assign(MAX_BUFFER_SIZE, 0.0f);
    allNotesOff();
}

HighLifeInstrument::~HighLifeInstrument()
{
    // the editor's window and a hosted plugin go before the instance
    closeEditor();
    hlhost::Release(impl_->hl.get());
}

// CHighLife+976772 (a VSTi hosted by HighLife) && +976776 (active):
// Mixer::fillBuffer adds outputBuffer(0/1) * 32767 to the stereo output then.
bool HighLifeInstrument::hostedPluginActive() const
{
    return hlhost::Active(impl_->hl.get());
}

std::unique_ptr<HighLifeInstrument> HighLifeInstrument::create()
{
    return std::unique_ptr<HighLifeInstrument>(new HighLifeInstrument());
}

void HighLifeInstrument::open() { impl_->hl->open(); }
void HighLifeInstrument::close() { impl_->hl->close(); }
void HighLifeInstrument::suspend() { impl_->hl->suspend(); }
void HighLifeInstrument::resume() { impl_->hl->resume(); }
void HighLifeInstrument::setSampleRate(float rate) { impl_->hl->setSampleRate(rate); }
void HighLifeInstrument::setBlockSize(int32_t frames) { impl_->hl->setBlockSize(frames); }
float HighLifeInstrument::getSampleRate() const { return impl_->hl->getSampleRate(); }
int32_t HighLifeInstrument::getBlockSize() const { return impl_->hl->getBlockSize(); }

void HighLifeInstrument::setParameter(int32_t index, float value)
{
    impl_->hl->setParameter(index, value);
}

float HighLifeInstrument::getParameter(int32_t index) const
{
    return impl_->hl->getParameter(index);
}

int32_t HighLifeInstrument::getProgram() const { return impl_->hl->getProgram(); }

void HighLifeInstrument::setProgram(int32_t program)
{
    // Upstream indexes the bank unchecked.
    if (program >= 0 && program < NumPrograms)
        impl_->hl->setProgram(program);
}

// Upstream sprintf()s the name as a format string into the 32-byte field;
// here it is copied (at most 31 characters).
void HighLifeInstrument::setProgramName(const std::string& name)
{
    hlf_Program& p = impl_->hl->bank.program[impl_->hl->user_program];
    std::memset(p.name, 0, sizeof p.name);
    std::strncpy(p.name, name.c_str(), sizeof p.name - 1);
}

std::string HighLifeInstrument::getProgramName() const
{
    const hlf_Program& p = impl_->hl->bank.program[impl_->hl->user_program];
    return std::string(p.name, strnlen(p.name, sizeof p.name));
}

std::string HighLifeInstrument::getParameterLabel(int32_t index) const
{
    char buf[512] = {};
    impl_->hl->getParameterLabel(index, buf);
    return buf;
}

std::string HighLifeInstrument::getParameterDisplay(int32_t index) const
{
    char buf[512] = {};
    impl_->hl->getParameterDisplay(index, buf);
    return buf;
}

std::string HighLifeInstrument::getParameterName(int32_t index) const
{
    char buf[512] = {};
    impl_->hl->getParameterName(index, buf);
    return buf;
}

// ---------------------------------------------------------------------------
// Chunk

// 0x415EB0: the program record, then each zone's record and its channels'
// samples. Upstream's objects are written in MED's layout.
void HighLifeInstrument::Impl::saveProgram(int index, std::vector<uint8_t>& dst) const
{
    const hlf_Program& p = hl->bank.program[index];
    OldProgram op;
    std::memset(&op, 0, sizeof op);
    op.version = p.version;
    std::memcpy(op.name, p.name, sizeof op.name);
    op.pZones = rawZonesPtr[size_t(index)];
    op.numZones = p.numZones;
    op.ply_mode = p.ply_mode;
    op.efx_dft = p.efx_dft;
    op.efx_dft_frq = p.efx_dft_frq;
    op.efx_chr = p.efx_chr;
    op.efx_chr_del = p.efx_chr_del;
    op.efx_chr_fdb = p.efx_chr_fdb;
    op.efx_chr_rat = p.efx_chr_rat;
    op.efx_chr_mod = p.efx_chr_mod;
    op.efx_del = p.efx_del;
    op.efx_del_del = p.efx_del_del;
    op.efx_del_fdb = p.efx_del_fdb;
    op.efx_del_cro = p.efx_del_cro;
    op.efx_del_syn = p.efx_del_syn;
    op.efx_rev = p.efx_rev;
    op.efx_rev_roo = p.efx_rev_roo;
    op.efx_rev_wid = p.efx_rev_wid;
    op.efx_rev_dam = p.efx_rev_dam;
    op.efx_rck = p.efx_rck;
    append(dst, op);

    const std::vector<uint32_t>& rawData = rawDataPtr[size_t(index)];
    for (int z = 0; z < p.numZones; ++z) {
        const hlf_Zone& zn = p.pZones[z];
        const hlf_Wave& w = *zn.pWave;
        OldZone oz;
        std::memset(&oz, 0, sizeof oz);
        std::memcpy(oz.name, zn.name, sizeof oz.name);
        std::memcpy(oz.path, w.path, sizeof oz.path);
        oz.num_channels = w.num_channels;
        oz.num_samples = w.num_samples;
        oz.sample_rate = w.sample_rate;
        oz.sample_reserved = w.sample_reserved;
        oz.mp_num_ticks = w.mp_num_ticks;
        oz.mp_synchro = zn.mp_synchro;
        oz.mp_gain = zn.mp_gain;
        oz.mp_pan = zn.mp_pan;
        oz.loop_start = w.loop_start;
        oz.loop_end = w.loop_end;
        oz.loop_mode = w.loop_mode;
        oz.loop_reserved = w.loop_reserved;
        std::memcpy(&oz.lo_input_range, &zn.lo_input_range, sizeof oz.lo_input_range);
        std::memcpy(&oz.hi_input_range, &zn.hi_input_range, sizeof oz.hi_input_range);
        oz.midi_root_key = zn.midi_root_key;
        oz.midi_fine_tune = zn.midi_fine_tune;
        oz.midi_coarse_tune = zn.midi_coarse_tune;
        oz.midi_trigger = zn.midi_trigger;
        oz.midi_keycents = zn.midi_keycents;
        std::memcpy(oz.cue_pos, zn.cue_pos, sizeof oz.cue_pos);
        oz.num_cues = zn.num_cues;
        oz.res_group = zn.res_group;
        oz.res_offby = zn.res_offby;
        oz.res_future0 = zn.res_future0;
        oz.res_future1 = zn.res_future1;
        oz.data = size_t(z) < rawData.size() ? rawData[size_t(z)] : 0;
        std::memcpy(&oz.sys_pit_rng, &zn.sys_pit_rng, ZoneParamBytes);
        append(dst, oz);

        const size_t n = size_t(std::max(w.num_samples, 0));
        for (int c = 0; c < w.num_channels; ++c) {
            if (c < MAX_CHAN_NUM && w.data[c] && w.data[c]->size >= int(n) + 2 * WAVE_PAD) {
                appendFloats(dst, w.data[c]->pBuf + WAVE_PAD, n);
            } else {
                dst.insert(dst.end(), n * sizeof(float), 0);
            }
        }
    }
}

// 0x415F50: re-initialise the program (0x41B8B0), read its record, then the
// zones: each record and, per channel, numSamples floats into a buffer of
// numSamples + 512 zeroed floats at +256. Every zone gets a wave of its own
// (MED's zone held these fields inline). Counts beyond what the data can
// hold are cut to it (MED allocated and read on regardless); channels past
// the second are skipped (HighLife plays at most two) and saved as zeros.
void HighLifeInstrument::Impl::loadProgram(int index, ChunkReader& in)
{
    hlf_Program& p = hl->bank.program[index];
    p.init();
    OldProgram op;
    in.read(&op, sizeof op);
    p.version = op.version;
    std::memcpy(p.name, op.name, sizeof p.name);
    p.ply_mode = op.ply_mode;
    p.efx_dft = op.efx_dft;
    p.efx_dft_frq = op.efx_dft_frq;
    p.efx_chr = op.efx_chr;
    p.efx_chr_del = op.efx_chr_del;
    p.efx_chr_fdb = op.efx_chr_fdb;
    p.efx_chr_rat = op.efx_chr_rat;
    p.efx_chr_mod = op.efx_chr_mod;
    p.efx_del = op.efx_del;
    p.efx_del_del = op.efx_del_del;
    p.efx_del_fdb = op.efx_del_fdb;
    p.efx_del_cro = op.efx_del_cro;
    p.efx_del_syn = op.efx_del_syn;
    p.efx_rev = op.efx_rev;
    p.efx_rev_roo = op.efx_rev_roo;
    p.efx_rev_wid = op.efx_rev_wid;
    p.efx_rev_dam = op.efx_rev_dam;
    p.efx_rck = op.efx_rck;
    rawZonesPtr[size_t(index)] = op.pZones;

    const int numZones = int(std::min<size_t>(size_t(std::max(op.numZones, 0)), in.remaining() / sizeof(OldZone)));
    std::vector<uint32_t>& rawData = rawDataPtr[size_t(index)];
    rawData.assign(size_t(numZones), 0);
    if (numZones == 0)
        return;
    p.pZones = new hlf_Zone[size_t(numZones)];
    p.zoneArraySize = numZones;
    p.numZones = numZones;
    for (int z = 0; z < numZones; ++z) {
        OldZone oz;
        in.read(&oz, sizeof oz);
        hlf_Zone& zn = p.pZones[z];
        zn.pBank = &hl->bank;
        std::memcpy(zn.name, oz.name, sizeof zn.name);
        zn.mp_synchro = oz.mp_synchro;
        zn.mp_gain = oz.mp_gain;
        zn.mp_pan = oz.mp_pan;
        std::memcpy(&zn.lo_input_range, &oz.lo_input_range, sizeof zn.lo_input_range);
        std::memcpy(&zn.hi_input_range, &oz.hi_input_range, sizeof zn.hi_input_range);
        zn.midi_root_key = oz.midi_root_key;
        zn.midi_fine_tune = oz.midi_fine_tune;
        zn.midi_coarse_tune = oz.midi_coarse_tune;
        zn.midi_trigger = oz.midi_trigger;
        zn.midi_keycents = oz.midi_keycents;
        std::memcpy(zn.cue_pos, oz.cue_pos, sizeof zn.cue_pos);
        zn.num_cues = oz.num_cues;
        zn.res_group = oz.res_group;
        zn.res_offby = oz.res_offby;
        zn.res_future0 = oz.res_future0;
        zn.res_future1 = oz.res_future1;
        std::memcpy(&zn.sys_pit_rng, &oz.sys_pit_rng, ZoneParamBytes);
        rawData[size_t(z)] = oz.data;

        // The wave: allocWave gives the zone its own (then the fields).
        const int channels = std::max(oz.num_channels, 0);
        const size_t fit = in.remaining() / sizeof(float) / size_t(std::max(channels, 1));
        const int samples = int(std::min<size_t>(size_t(std::max(oz.num_samples, 0)), fit));
        zn.pWave = &hl->bank.defaultWave;
        zn.allocWave(std::min(channels, int(MAX_CHAN_NUM)), samples);
        hlf_Wave& w = *zn.pWave;
        std::memcpy(w.path, oz.path, sizeof w.path);
        w.num_channels = oz.num_channels;
        w.num_samples = samples;
        w.sample_rate = oz.sample_rate;
        w.sample_reserved = oz.sample_reserved;
        w.mp_num_ticks = oz.mp_num_ticks;
        w.loop_start = oz.loop_start;
        w.loop_end = oz.loop_end;
        w.loop_mode = oz.loop_mode;
        w.loop_reserved = oz.loop_reserved;
        w.midi_root_key = oz.midi_root_key;
        for (int c = 0; c < channels; ++c) {
            if (c < MAX_CHAN_NUM)
                in.read(w.data[c]->pBuf + WAVE_PAD, size_t(samples) * sizeof(float));
            else
                in.pos += size_t(samples) * sizeof(float);
        }
    }
}

// 0x40B180
std::vector<uint8_t> HighLifeInstrument::getChunk(bool isPreset) const
{
    std::vector<uint8_t> out;
    if (isPreset) {
        impl_->saveProgram(impl_->hl->user_program, out);
    } else {
        for (int p = 0; p < NUM_PROGRAMS; ++p)
            impl_->saveProgram(p, out);
    }
    return out;
}

// 0x40BB80
void HighLifeInstrument::setChunk(const uint8_t* data, size_t size, bool isPreset)
{
    // Voices still sounding keep their zone index and play on from the new
    // zone (as in MED; the voice stops if its position is past the end).
    ChunkReader in{data, data ? size : 0};
    if (isPreset) {
        impl_->loadProgram(impl_->hl->user_program, in);
    } else {
        for (int p = 0; p < NUM_PROGRAMS; ++p)
            impl_->loadProgram(p, in);
    }
}

// ---------------------------------------------------------------------------
// Notes

// 0x416490 (upstream plug_trigger, with the tag): starts a voice for every
// zone of the current program the input state falls in.
void HighLifeInstrument::Impl::trigger(bool legato, int state, int tag)
{
    CHighLife& h = *hl;
    hlf_Program* prg = &h.bank.program[h.user_program];
    const float modWheel = h.getParameter(2);
    HIGHLIFE_INPUT_STATE* is = &h.midi_state;
    int monoLeg = 0;

    for (int z = 0; z < prg->numZones; ++z) {
        hlf_Zone* pz = &prg->pZones[z];
        bool valid = pz->midi_trigger == state;
        if (is->midi_key < pz->lo_input_range.midi_key) valid = false;
        if (is->midi_key > pz->hi_input_range.midi_key) valid = false;
        if (is->midi_vel < pz->lo_input_range.midi_vel) valid = false;
        if (is->midi_vel > pz->hi_input_range.midi_vel) valid = false;
        if (is->midi_bend < pz->lo_input_range.midi_bend) valid = false;
        if (is->midi_bend > pz->hi_input_range.midi_bend) valid = false;
        if (is->midi_chanaft < pz->lo_input_range.midi_chanaft) valid = false;
        if (is->midi_chanaft > pz->hi_input_range.midi_chanaft) valid = false;
        if (is->midi_polyaft < pz->lo_input_range.midi_polyaft) valid = false;
        if (is->midi_polyaft > pz->hi_input_range.midi_polyaft) valid = false;
        for (int cc = 0; cc < 128; ++cc) {
            if (is->midi_cc[cc] < pz->lo_input_range.midi_cc[cc]) valid = false;
            if (is->midi_cc[cc] > pz->hi_input_range.midi_cc[cc]) valid = false;
        }
        if (!valid)
            continue;

        // "Off by": release voices of another group this zone's group cuts.
        for (int v = 0; v < MAX_POLYPHONY; ++v) {
            CHighLifeVoice& pv = h.voice[v];
            if (pv.is_working() && pv.playzone < prg->numZones) {
                const hlf_Zone& vz = prg->pZones[pv.playzone];
                if (vz.res_group != pz->res_group && vz.res_offby == pz->res_group)
                    pv.release();
            }
        }

        int v = -1;
        if (prg->ply_mode >= 2)
            v = h.plug_get_free_voice();
        else if (monoLeg < MAX_POLYPHONY)
            v = monoLeg++;
        if (v >= 0) {
            h.voice[v].trigger(prg, z, is, h.user_last_key, legato, modWheel, prg->ply_mode);
            voiceTag[size_t(v)] = tag;   // MED: stored by the voice trigger 0x41CD00 (+72)
        }

        if (h.user_sed_zone != z) {
            h.user_sed_zone = z;
            h.gui_refresh();
        }
    }
}

// 0x416EA0
void HighLifeInstrument::noteOn(int note, int velocity, int tag)
{
    CHighLife& h = *impl_->hl;
    const int key = note & 0xFF;
    const int vel = velocity & 0xFF;
    if (key > 127)
        return;   // MED wrote user_keyb_sta[key] unchecked
    bool legato = false;
    for (int k = 0; k < 128; ++k) {
        if (h.user_keyb_sta[k])
            legato = true;
    }
    if (tag >= 0 && tag < int(impl_->keyOfTag.size()))
        impl_->keyOfTag[size_t(tag)] = key;
    h.user_keyb_sta[key] = 1;
    h.user_last_key = h.midi_state.midi_key;
    h.midi_state.midi_key = key;
    h.midi_state.midi_vel = vel;
    impl_->trigger(legato, 0, tag);
    // and to a VSTi hosted inside HighLife (MED queued 0x90 key vel for it)
    hlhost::SendMidi(&h, 0x90, uint8_t(key), uint8_t(vel));
}

// 0x4171D0: releases the tag's voices (poly) or, mono / legato, glides back
// to the highest key still held or releases everything.
void HighLifeInstrument::noteOff(int tag)
{
    CHighLife& h = *impl_->hl;
    Impl& m = *impl_;
    const hlf_Program& prg = h.bank.program[h.user_program];
    if (tag >= 0 && tag < int(m.keyOfTag.size()) && m.keyOfTag[size_t(tag)]) {
        // the hosted VSTi's note off (keyOfTag kept the tag's key for it)
        hlhost::SendMidi(&h, 0x80, uint8_t(m.keyOfTag[size_t(tag)]), 64);
        m.keyOfTag[size_t(tag)] = 0;
    }

    for (int v = 0; v < MAX_POLYPHONY; ++v) {
        CHighLifeVoice& pv = h.voice[v];
        if (pv.is_working() && m.voiceTag[size_t(v)] == tag) {
            const int key = pv.midi_curr_key;
            if (key >= 0 && key <= 127)
                h.user_keyb_sta[key] = 0;
        }
    }

    if (prg.ply_mode == 2) {
        for (int v = 0; v < MAX_POLYPHONY; ++v) {
            if (h.voice[v].is_working() && m.voiceTag[size_t(v)] == tag)
                h.voice[v].release();
        }
    } else {
        int held = -1;
        for (int k = 0; k < 128; ++k) {
            if (h.user_keyb_sta[k])
                held = k;
        }
        if (held >= 0) {
            if (held != h.midi_state.midi_key)
                noteOn(held, h.midi_state.midi_vel, tag);
        } else {
            for (int v = 0; v < MAX_POLYPHONY; ++v)
                h.voice[v].release();
        }
    }
}

// 0x4160A0: upstream's plug_all_sounds_off (input state reset, voices cut,
// keys up, chorus and delay flushed) and the tag table cleared.
void HighLifeInstrument::allNotesOff()
{
    impl_->hl->plug_all_sounds_off();
    impl_->keyOfTag.fill(0);
    hlhost::SendMidi(impl_->hl.get(), 0xB0, 123, 0);   // a hosted VSTi: all notes off
}

// ---------------------------------------------------------------------------
// Render

// 0x416850, the block render as MED patched it. Every running voice renders
// into the voice buffer, which MED cleared once per block and the voice
// overwrote (MED's voice render, 0x41BD50, stores its output and writes no
// effect sends); a voice that stops inside the block leaves the rest of the
// buffer as the previous voice wrote it, and that is mixed too: kept.
// Upstream's voice adds and writes sends, so it renders into a buffer of
// -0.0 (adding to -0.0 gives the sample, +0.0 for a zero one) and what it
// wrote is copied over: up to where the trailing -0.0 run starts when it
// stopped early (it then returns without counting the block).
//
// A voice whose tag is a mix channel is added into that channel's output;
// the rest went into HighLife's own mix, whose effects (daft phaser,
// chorus, delay, reverb, compressor) MED still ran but never output: none
// of that is computed here.
void HighLifeInstrument::Impl::renderBlock(int frames, int frameOffset)
{
    CHighLife& h = *hl;
    hlf_Program* prg = &h.bank.program[h.user_program];
    const size_t n = size_t(frames);

    std::fill_n(voiceL.begin(), n, 0.0f);
    std::fill_n(voiceR.begin(), n, 0.0f);

    const float sampleRate = h.getSampleRate();
    const float tempo = float(mix.mixerUnk75620);
    const float modWheel = float(double(h.midi_state.midi_cc[1]) * double(0.0078740157f));
    const float pitchBend = float(double(h.midi_state.midi_bend) * double(0.00012207031f));
    float* const s = sends.data();

    for (int v = 0; v < MAX_POLYPHONY; ++v) {
        CHighLifeVoice& pv = h.voice[v];
        if (!pv.is_working())
            continue;

        std::fill_n(tmpL.begin(), n, -0.0f);
        std::fill_n(tmpR.begin(), n, -0.0f);
        std::fill_n(sends.begin(), n, 0.0f);
        const int countBefore = pv.trigger_count;
        pv.process(prg, tmpL.data(), tmpR.data(), s, s, s, s, s, s, frames, pitchBend, modWheel, tempo,
                   sampleRate);
        size_t written = n;
        if (pv.trigger_count == countBefore) {
            while (written > 0 && tmpL[written - 1] == 0.0f && std::signbit(tmpL[written - 1])
                   && tmpR[written - 1] == 0.0f && std::signbit(tmpR[written - 1]))
                --written;
        }
        std::copy_n(tmpL.begin(), written, voiceL.begin());
        std::copy_n(tmpR.begin(), written, voiceR.begin());

        const int32_t tag = voiceTag[size_t(v)];
        if (tag < 0 || uint32_t(tag) >= mix.numChannels || !mix.channelOut || !mix.channelOut[tag])
            continue;

        // master volume * 32767, the channel's pan (0.5 without one).
        const double g = double(h.user_master_volume) * double(32767.0f);
        double gl = g;
        double gr = g;
        const double pan = mix.channelPan ? double(mix.channelPan[tag]) : 0.5;
        if (0.5 < pan)
            gl = g * (1.0 - pan) + g * (1.0 - pan);
        else
            gr = g * pan + g * pan;

        if (mix.stereo) {
            int32_t* dst = mix.channelOut[tag] + 2 * frameOffset;
            for (size_t i = 0; i < n; ++i) {
                dst[2 * i] = mixmath::wadd(dst[2 * i], mixmath::ftol(double(voiceL[i]) * gl));
                dst[2 * i + 1] = mixmath::wadd(dst[2 * i + 1], mixmath::ftol(double(voiceR[i]) * gr));
            }
        } else {
            int32_t* dst = mix.channelOut[tag] + frameOffset;
            const double gm = (gr + gl) * 0.5;
            for (size_t i = 0; i < n; ++i)
                dst[i] = mixmath::wadd(dst[i], mixmath::ftol((double(voiceR[i]) + double(voiceL[i])) * gm));
        }
    }
}

// 0x417440: MED also played the VST events queued by processEvents here,
// block by block; nothing in libmed queues any (no MIDI input to HighLife),
// so the whole slice is one block (split at MAX_BUFFER_SIZE, the size of
// HighLife's buffers, which MED's callers never exceeded). The outputs are
// cleared afterwards: in MED they only carried a plugin hosted by HighLife.
void HighLifeInstrument::render(float** outs, int frames)
{
    if (frames <= 0)
        return;
    impl_->hl->midi_num_events = 0;
    for (int done = 0; done < frames;) {
        const int n = std::min(frames - done, int(MAX_BUFFER_SIZE));
        impl_->renderBlock(n, done);
        done += n;
    }
    if (outs) {
        for (int i = 0; i < 2; ++i) {
            if (outs[i])
                std::memset(outs[i], 0, size_t(frames) * sizeof(float));
        }
        // a VSTi hosted inside HighLife plays into them (Mixer::fillBuffer
        // adds them to the mix: hostedPluginActive)
        if (outs[0] && outs[1] && hlhost::Active(impl_->hl.get()))
            impl_->hl->host_process_mix(outs[0], outs[1], frames);
    }
}

std::vector<float>& HighLifeInstrument::outputBuffer(int ch)
{
    return impl_->out[size_t(ch & 1)];
}

void HighLifeInstrument::setMixContext(const MixContext& ctx) { impl_->mix = ctx; }

// ---------------------------------------------------------------------------
// Additions

// CHighLife::tool_sample_import_dlg's per-file body, for one file.
bool HighLifeInstrument::importSample(const std::string& path)
{
    CHighLife& h = *impl_->hl;
    hlf_Program* prg = &h.bank.program[h.user_program];
    std::vector<char> name(path.begin(), path.end());
    name.push_back(0);
    if (!std::ifstream(path, std::ios::binary))
        return false;   // upstream checked every file opens before importing any
    sbFileName::getTitle(name.data(), prg->name, int(sizeof prg->name) - 1);
    int index = 0;
    hlf_Zone* z = prg->allocZone(&index);
    if (z->loadWave(nullptr, name.data()) == 0) {
        prg->deleteZone(index);
        return false;
    }
    impl_->rawDataPtr[size_t(h.user_program)].resize(size_t(prg->numZones), 0);
    h.user_sed_zone = prg->numZones - 1;
    h.user_sed_adapt = 1;
    return true;
}

int HighLifeInstrument::zoneCount() const
{
    return impl_->hl->bank.program[impl_->hl->user_program].numZones;
}

int HighLifeInstrument::activeVoiceCount() const
{
    int n = 0;
    for (int v = 0; v < MAX_POLYPHONY; ++v) {
        if (impl_->hl->voice[v].is_working())
            ++n;
    }
    return n;
}

// ---------------------------------------------------------------------------
// Editor: not yet (HighLife's Win32 editor is not built; the UI is a later
// stage).

// The editor: upstream's CHighLifeEditor::open (0x40E... in MED: vtable +12)
// makes its window through libmed's windows.h (HighLifeWin32.cpp), a pixel
// surface; everything HighLife does with it then goes through its own
// window procedure (Highlife.cpp WindowProc), sent by hlwin::Send.
namespace {
HWND EditorWindow(CHighLife& h)
{
    auto* ed = static_cast<CHighLifeEditor*>(h.getEditor());
    return (ed && IsWindow(ed->hwnd)) ? ed->hwnd : nullptr;
}
} // namespace

bool HighLifeInstrument::openEditor(void*)
{
    if (impl_->editorOpen)
        return true;
    auto* ed = static_cast<CHighLifeEditor*>(impl_->hl->getEditor());
    if (!ed || !ed->open(nullptr) || !IsWindow(ed->hwnd))
        return false;
    impl_->editorOpen = true;
    InvalidateRect(ed->hwnd, nullptr, FALSE);
    return true;
}

void HighLifeInstrument::closeEditor()
{
    if (!impl_->editorOpen)
        return;
    impl_->editorOpen = false;
    hlhost::StopFreeze(impl_->hl.get());
    if (auto* ed = static_cast<CHighLifeEditor*>(impl_->hl->getEditor())) {
        ed->close();
        ed->hwnd = nullptr;
    }
}

bool HighLifeInstrument::isEditorOpen() const { return impl_->editorOpen; }

void HighLifeInstrument::idleEditor()
{
    if (HWND w = EditorWindow(*impl_->hl)) {
        hlwin::Send(w, WM_TIMER, 1, 0, 0, 0);
        hlhost::Step(impl_->hl.get(), w);   // a freeze: its next zone
        hlwin::Paint(w);
    }
}

void HighLifeInstrument::editorMouse(EditorMouse kind, int x, int y)
{
    HWND w = EditorWindow(*impl_->hl);
    if (!w || hlhost::Freezing(impl_->hl.get()))
        return;   // (a freeze was modal)
    const UINT msg = kind == EditorMouse::Down ? WM_LBUTTONDOWN : kind == EditorMouse::Up ? WM_LBUTTONUP : WM_MOUSEMOVE;
    hlwin::Send(w, msg, 0, LPARAM((y & 0xFFFF) << 16 | (x & 0xFFFF)), x, y);
    hlwin::Paint(w);
}

const uint32_t* HighLifeInstrument::editorPixels()
{
    HWND w = EditorWindow(*impl_->hl);
    if (!w)
        return nullptr;
    hlwin::Paint(w);
    int width = 0, height = 0;
    return hlwin::Pixels(w, width, height);
}

uint64_t HighLifeInstrument::editorVersion() const
{
    HWND w = EditorWindow(*impl_->hl);
    return w ? hlwin::Version(w) : 0;
}

bool HighLifeInstrument::editorBusy() { return hlwin::Busy(); }
void HighLifeInstrument::editorCancelQuestion() { hlwin::CancelQuestion(); }

} // namespace med
