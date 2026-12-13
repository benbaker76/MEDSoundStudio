// HighLife's data model methods: hlf_Wave, hlf_Zone, hlf_Program, hlf_Bank
// (declared in third_party/highlife/Highlife/HighLifeVoice.h). Upstream's
// HighLifeSample/Zone/Program/Bank.cpp, which define them, are missing from
// the submodule, so they are written here: the defaults and the arithmetic
// are MED.exe's (its older HighLife build had the same model with the wave
// inline in the zone; see HighLifeCompat.h), the ownership rules are ours:
//
//  * a program owns its zone array (pZones, zoneArraySize slots, numZones
//    used); zones are plain data, copied bytewise (hlf_Zone::assign), and
//    their destructor frees nothing, so the voices' rampzone copies are safe;
//  * a zone without a sample points at its bank's defaultWave (never freed);
//    a zone's own wave (allocWave) is reference counted (useCount) and freed
//    by clearWave / deleteZone / deleteAllZones;
//  * a wave's channels beyond num_channels (and all of them for an empty
//    wave) point at one shared silent buffer, so the voice code, which reads
//    data[0] and data[num_channels == 2] unconditionally, never meets null.
#include "HighLifeDefines.h"
#include "HighLifeVoice.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// The silent channel every unused data[] slot points at: enough padding for
// the interpolators around position 0 (WAVE_PAD each side).
sbSoundBuf* silentBuffer()
{
    static sbSoundBuf buf(2 * WAVE_PAD + 8);
    return &buf;
}

void copyString(char* dst, size_t cap, const char* src)
{
    std::strncpy(dst, src, cap - 1);
    dst[cap - 1] = 0;
}

void initInputRange(HIGHLIFE_INPUT_STATE& lo, HIGHLIFE_INPUT_STATE& hi)
{
    lo.midi_key = 0;
    hi.midi_key = 127;
    lo.midi_vel = 0;
    hi.midi_vel = 127;
    for (int cc = 0; cc < 128; ++cc) {
        lo.midi_cc[cc] = 0;
        hi.midi_cc[cc] = 127;
    }
    lo.midi_bend = -8192;
    hi.midi_bend = 0x2000;
    lo.midi_chanaft = 0;
    hi.midi_chanaft = 127;
    lo.midi_polyaft = 0;
    hi.midi_polyaft = 127;
}

void setPar(RTPAR& p, float value)
{
    p.value = value;
    p.sense = 0.0f;
    p.ctrln = 1;
}

} // namespace

// ---------------------------------------------------------------------------
// hlf_Wave

hlf_Wave::~hlf_Wave()
{
    for (int c = 0; c < MAX_CHAN_NUM; ++c) {
        if (data[c] && data[c] != silentBuffer())
            delete data[c];
        data[c] = nullptr;
    }
}

// 0x41B220 (times 16 at its caller 0x41B330): the sample's length in
// 120-BPM beats (two per second), rounded to the nearer whole beat (a tie
// rounds down), 16 ticks per beat.
void hlf_Wave::setNumTicks()
{
    const int rate2 = 240 * sample_rate / 120;
    if (rate2 == 0) {
        mp_num_ticks = 0;
        return;
    }
    const double beats = double(num_samples) / double(rate2);
    const double lo = std::floor(beats);
    const double hi = std::ceil(beats);
    mp_num_ticks = 16 * int(beats - lo <= hi - beats ? lo : hi);
}

// ---------------------------------------------------------------------------
// hlf_Zone

hlf_Zone::hlf_Zone(hlf_Bank* bank)
{
    std::memset(static_cast<void*>(this), 0, sizeof(hlf_Zone));
    defZoneInit(bank);
}

hlf_Zone::~hlf_Zone() = default;

hlf_Zone& hlf_Zone::assign(const hlf_Zone& zone)
{
    if (this != &zone)
        std::memcpy(static_cast<void*>(this), static_cast<const void*>(&zone), sizeof(hlf_Zone));
    return *this;
}

// 0x41AD40: MED's zone defaults (the wave's part is the bank's defaultWave,
// hlf_Bank::initDefaultWave).
void hlf_Zone::defZoneInit(hlf_Bank* bank)
{
    pBank = bank;
    pWave = bank ? &bank->defaultWave : nullptr;
    initInputRange(lo_input_range, hi_input_range);
    copyString(name, sizeof name, "Untitled");
    res_group = 0;
    res_offby = 0;
    res_future0 = 0;
    res_future1 = 0;
    std::memset(cue_pos, 0, sizeof cue_pos);
    num_cues = 0;
    vel_amp = 1.0f;
    vel_mod = 0.0f;
    sys_pit_rng = 0.083333336f;
    mod_lfo_syn = 0.0f;
    glide_auto = 0.0f;
    midi_coarse_tune = 0;
    midi_root_key = 60;
    midi_fine_tune = 0;
    midi_trigger = 0;
    midi_keycents = 100;
    mp_gain = 0;
    mp_pan = 0;
    mp_synchro = 0;
    setPar(glide, 0.0f);
    setPar(flt_cut_frq, 1.0f);
    setPar(flt_res_amt, 0.0f);
    flt_type = 0.0f;
    flt_kbd_trk = 0.0f;
    flt_vel_trk = 0.0f;
    setPar(mod_lfo_phs, 1.0f);
    setPar(mod_lfo_rat, 0.69999999f);
    setPar(mod_lfo_amp, 0.0f);
    setPar(mod_lfo_cut, 0.5f);
    setPar(mod_lfo_res, 0.5f);
    setPar(mod_lfo_pit, 0.5f);
    setPar(mod_env_att, 0.0f);
    setPar(mod_env_dec, 0.5f);
    setPar(mod_env_sus, 0.5f);
    setPar(mod_env_rel, 0.1f);
    setPar(mod_env_pit, 0.5f);
    setPar(mod_env_cut, 0.5f);
    setPar(amp_env_att, 0.0f);
    setPar(amp_env_dec, 0.5f);
    setPar(amp_env_sus, 1.0f);
    setPar(amp_env_rel, 0.2f);
    setPar(amp_env_amt, 1.0f);
    setPar(efx_chr_lev, 0.0f);
    setPar(efx_del_lev, 0.0f);
    setPar(efx_rev_lev, 0.0f);
}

// A zone's parameters from another (the sfz importer starts each region from
// the bank's defaultZone); the zone keeps its own wave and bank.
void hlf_Zone::init(hlf_Zone* zone)
{
    hlf_Wave* const wave = pWave;
    hlf_Bank* const bank = pBank;
    assign(*zone);
    pWave = wave;
    pBank = bank;
}

// Releases the zone's wave and points it back at the bank's default.
void hlf_Zone::clearWave()
{
    if (pWave && (!pBank || pWave != &pBank->defaultWave)) {
        if (--pWave->useCount <= 0)
            delete pWave;
    }
    pWave = pBank ? &pBank->defaultWave : nullptr;
}

// 0x41B970: channel buffers of numSamples + 2 * WAVE_PAD zeroed floats. The
// zone gets a wave of its own first if it has none (one with the default
// wave's properties: 44100 Hz, no loop, 4 ticks).
void hlf_Zone::allocWave(int const channels, int const samples)
{
    if (!pWave || (pBank && pWave == &pBank->defaultWave) || pWave->useCount > 1) {
        hlf_Wave* const from = pWave;
        if (pWave && pWave->useCount > 1 && (!pBank || pWave != &pBank->defaultWave))
            --pWave->useCount;
        pWave = new hlf_Wave();
        if (from) {
            std::memcpy(pWave->path, from->path, sizeof pWave->path);
            pWave->sample_rate = from->sample_rate;
            pWave->sample_reserved = from->sample_reserved;
            pWave->mp_num_ticks = from->mp_num_ticks;
            pWave->loop_start = from->loop_start;
            pWave->loop_end = from->loop_end;
            pWave->loop_mode = from->loop_mode;
            pWave->loop_reserved = from->loop_reserved;
            pWave->midi_root_key = from->midi_root_key;
            pWave->midi_detune = from->midi_detune;
        } else {
            pWave->sample_rate = 44100;
            pWave->mp_num_ticks = 4;
        }
        pWave->useCount = 1;
    }
    for (int c = 0; c < MAX_CHAN_NUM; ++c) {
        if (pWave->data[c] != silentBuffer())
            delete pWave->data[c];
        pWave->data[c] = silentBuffer();
    }
    const int n = std::clamp(channels, 0, int(MAX_CHAN_NUM));
    pWave->num_channels = n;
    pWave->num_samples = std::max(samples, 0);
    for (int c = 0; c < n; ++c)
        pWave->data[c] = new sbSoundBuf(pWave->num_samples + 2 * WAVE_PAD);
}

// ---------------------------------------------------------------------------
// hlf_Program

// 0x41B8B0: frees the zones (0x41B1D0), then MED's program defaults.
void hlf_Program::init()
{
    deleteAllZones();
    hlf_Bank* const bank = pBank;
    std::memset(static_cast<void*>(this), 0, sizeof(hlf_Program));
    pBank = bank;
    copyString(name, sizeof name, "---");
    efx_dft_frq = 0.40000001f;
    efx_dft = 0;
    efx_chr_del = 0.30000001f;
    efx_chr = 0;
    efx_del = 0;
    efx_chr_fdb = 0.0f;
    efx_del_cro = 0;
    efx_del_syn = 0;
    efx_rev = 0;
    efx_chr_rat = 0.30000001f;
    efx_rck = 0;
    efx_chr_mod = 0.5f;
    ply_mode = 2;
    efx_del_del = 0.5f;
    efx_del_fdb = 0.5f;
    efx_rev_roo = 0.75f;
    efx_rev_wid = 0.75f;
    efx_rev_dam = 0.25f;
}

// Appends a zone with the default settings; *zone_index gets its index.
hlf_Zone* hlf_Program::allocZone(int* zone_index)
{
    if (numZones >= zoneArraySize || !pZones) {
        const int size = zoneArraySize + ZONE_ARRAY_STEP;
        hlf_Zone* zones = new hlf_Zone[size];
        for (int z = 0; z < numZones; ++z)
            zones[z].assign(pZones[z]);
        delete[] pZones;
        pZones = zones;
        zoneArraySize = size;
    }
    const int index = numZones++;
    hlf_Zone* const zone = &pZones[index];
    std::memset(static_cast<void*>(zone), 0, sizeof(hlf_Zone));
    zone->defZoneInit(pBank);
    if (zone_index)
        *zone_index = index;
    return zone;
}

void hlf_Program::deleteZone(int const zone_index)
{
    if (zone_index < 0 || zone_index >= numZones)
        return;
    pZones[zone_index].clearWave();
    for (int z = zone_index + 1; z < numZones; ++z)
        pZones[z - 1].assign(pZones[z]);
    --numZones;
}

// 0x41B1D0 (each zone's samples freed by 0x41B0C0).
void hlf_Program::deleteAllZones()
{
    for (int z = 0; z < numZones; ++z)
        pZones[z].clearWave();
    delete[] pZones;
    pZones = nullptr;
    numZones = 0;
    zoneArraySize = 0;
}

// ---------------------------------------------------------------------------
// hlf_Bank

hlf_Bank::hlf_Bank()
{
    init();
}

hlf_Bank::~hlf_Bank()
{
    for (int p = 0; p < NUM_PROGRAMS; ++p)
        program[p].deleteAllZones();
    clearDefaultWave();
}

// 0x41B940: every program to MED's defaults.
void hlf_Bank::init()
{
    initDefaultWave();
    defaultZone.defZoneInit(this);
    for (int p = 0; p < NUM_PROGRAMS; ++p) {
        program[p].pBank = this;
        program[p].init();
    }
}

void hlf_Bank::setRoot()
{
    for (int p = 0; p < NUM_PROGRAMS; ++p) {
        program[p].pBank = this;
        for (int z = 0; z < program[p].numZones; ++z)
            program[p].pZones[z].pBank = this;
    }
    defaultZone.pBank = this;
}

// The wave of an already loaded file, to share it (upstream's sample reuse).
hlf_Wave* hlf_Bank::findSampleInBank(hlf_Bank* bank, char* fileName)
{
    if (!bank || !fileName)
        return nullptr;
    for (int p = 0; p < NUM_PROGRAMS; ++p) {
        const hlf_Program& prg = bank->program[p];
        for (int z = 0; z < prg.numZones; ++z) {
            hlf_Wave* w = prg.pZones[z].pWave;
            if (w && w != &bank->defaultWave && std::strcmp(w->path, fileName) == 0)
                return w;
        }
    }
    return nullptr;
}

// The wave part of MED's zone defaults (0x41AD40): no sample, 44100 Hz,
// path "Not Available", 4 ticks, no loop.
void hlf_Bank::initDefaultWave()
{
    defaultWave.init();
    copyString(defaultWave.path, sizeof defaultWave.path, "Not Available");
    defaultWave.sample_rate = 44100;
    defaultWave.mp_num_ticks = 4;
    defaultWave.midi_root_key = 60;
    defaultWave.useCount = 1;
    for (int c = 0; c < MAX_CHAN_NUM; ++c)
        defaultWave.data[c] = silentBuffer();
}

void hlf_Bank::clearDefaultWave()
{
    for (int c = 0; c < MAX_CHAN_NUM; ++c)
        defaultWave.data[c] = silentBuffer();
}
