// MED.exe's HighLife records: the raw structs its HighLife build saved into
// songs ('HILI' instrument data, MMD instrument type -3) through getChunk /
// setChunk (0x40B180 / 0x40BB80; per program save 0x415EB0, load 0x415F50).
// MED.exe was built from the discoDSP HighLife release before the 2009
// Sumerauer refactor that third_party/highlife has: the program record has no
// zoneArraySize / pBank (116 bytes, upstream 124), and the zone record holds
// the wave's properties and its channel-pointer array inline (3008 bytes;
// upstream moved them into hlf_Wave).
//
// How the layouts were established (MED.exe addresses):
//  * sizes: the save writes 116 then numZones x 3008 bytes (0x415EB0); the
//    program array is at CHighLife+2112, stride 116 (every "116 * program +
//    2112"), and zones are indexed "3008 * zone" (0x416490, 0x41BD50).
//  * HLProgram: numZones +40 and pZones +36 (save / load loops); ply_mode +44
//    ("== 2" poly in noteOff 0x4171D0 / trigger 0x416490); the effect block
//    +48..+112 from the block render 0x416850 (efx_dft +48 / frq +52 into the
//    phaser, efx_chr +56 with +60..+72 into the chorus, efx_del +76 with
//    +80..+92 into the delay, efx_rev +96 with +100..+108 into the reverb,
//    efx_rck +112 the compressor), the defaults of 0x41B8B0 (name "---" at +4,
//    ply_mode 2, ...). Field order = upstream's hlf_Program minus its two new
//    fields.
//  * HLZone: name +0 / path +260 (loadWave 0x41B330: GetFileTitle into +0,
//    strcpy of the file name into +260); num_channels +520 / num_samples
//    +524 / channel pointers +2696 (save 0x415EB0, alloc 0x41B970);
//    sample_rate +528 and mp_num_ticks +536 (0x41B330: ticks from +524 / +528
//    stored at +536); the voice render 0x41BD50 reads mp_synchro +540 (with
//    +536), mp_gain +544 (pow(10, x / 20)), mp_pan +548 (x / 50 * .5 + .5),
//    loop start / end / mode +552 / +556 / +560, root / fine / coarse /
//    keycents +1632 / +1636 / +1640 / +1648, sys_pit_rng +2700, vel_mod /
//    vel_amp +2704 / +2708, flt_type +2728, kbd / vel tracking +2732 / +2736,
//    the fx send levels +2972 / +2984 / +2996; the trigger 0x416490 compares
//    lo / hi input ranges +568 / +1100 (key, vel, cc[128], bend, chan- and
//    poly-aftertouch) and midi_trigger +1644, res_group / res_offby +2680 /
//    +2684 (the "off by" release); the wav loader 0x41E750 writes loop and
//    inst-chunk fields; the zone defaults 0x41AD40 cover every field up to
//    +3004. Field order from +2700 on = upstream's hlf_Zone from sys_pit_rng.
//  * channel data: +2696 points at numChannels float* buffers of numSamples
//    + 512 floats; the samples start at buffer + 256 floats (+1024 bytes);
//    the 256-float pads each side are zero (load 0x415F50 fills them with
//    0x41B750(buf, n, 0) = memset 0: not the 1e-14 noise its other mode makes).
//
// The pointer fields (HLProgram+36, HLZone+2696) are MED's heap addresses on
// save and ignored on load.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>

namespace med::hlcompat {

static_assert(std::endian::native == std::endian::little,
              "MED's HighLife records are little-endian and read as raw structs");

// HIGHLIFE_INPUT_STATE (532 bytes): unchanged upstream.
struct OldInputState {
    int32_t midi_key;           // +0
    int32_t midi_vel;           // +4
    int32_t midi_cc[128];       // +8
    int32_t midi_bend;          // +520
    int32_t midi_chanaft;       // +524
    int32_t midi_polyaft;       // +528
};
static_assert(sizeof(OldInputState) == 532);

// RTPAR (12 bytes): unchanged upstream.
struct OldRtPar {
    float value;                // +0
    float sense;                // +4
    int32_t ctrln;              // +8
};
static_assert(sizeof(OldRtPar) == 12);

// hlf_Program as MED.exe saved it (116 bytes).
struct OldProgram {
    int32_t version;            // +0
    char name[32];              // +4
    uint32_t pZones;            // +36  pointer (garbage on save, ignored on load)
    int32_t numZones;           // +40
    int32_t ply_mode;           // +44  0 mono, 1 legato, 2 poly
    int32_t efx_dft;            // +48
    float efx_dft_frq;          // +52
    int32_t efx_chr;            // +56
    float efx_chr_del;          // +60
    float efx_chr_fdb;          // +64
    float efx_chr_rat;          // +68
    float efx_chr_mod;          // +72
    int32_t efx_del;            // +76
    float efx_del_del;          // +80
    float efx_del_fdb;          // +84
    int32_t efx_del_cro;        // +88
    int32_t efx_del_syn;        // +92
    int32_t efx_rev;            // +96
    float efx_rev_roo;          // +100
    float efx_rev_wid;          // +104
    float efx_rev_dam;          // +108
    int32_t efx_rck;            // +112
};
static_assert(sizeof(OldProgram) == 116);
static_assert(offsetof(OldProgram, pZones) == 36 && offsetof(OldProgram, numZones) == 40);
static_assert(offsetof(OldProgram, ply_mode) == 44 && offsetof(OldProgram, efx_dft_frq) == 52);
static_assert(offsetof(OldProgram, efx_del) == 76 && offsetof(OldProgram, efx_rck) == 112);

// hlf_Zone as MED.exe saved it (3008 bytes): the 2009 hlf_Zone with
// hlf_Wave's fields (path .. loop_reserved, data) inline.
struct OldZone {
    char name[260];             // +0    _MAX_PATH
    char path[260];             // +260  (upstream: hlf_Wave::path)
    int32_t num_channels;       // +520  (hlf_Wave)
    int32_t num_samples;        // +524  (hlf_Wave)
    int32_t sample_rate;        // +528  (hlf_Wave)
    int32_t sample_reserved;    // +532  (hlf_Wave)
    int32_t mp_num_ticks;       // +536  (hlf_Wave)
    int32_t mp_synchro;         // +540
    int32_t mp_gain;            // +544  dB
    int32_t mp_pan;             // +548  -50..50
    int32_t loop_start;         // +552  (hlf_Wave)
    int32_t loop_end;           // +556  (hlf_Wave)
    int32_t loop_mode;          // +560  (hlf_Wave) 0 off, 1 fwd, 2 bidi, 3 bwd, 4 fwd sustained
    int32_t loop_reserved;      // +564  (hlf_Wave)
    OldInputState lo_input_range;  // +568
    OldInputState hi_input_range;  // +1100
    int32_t midi_root_key;      // +1632
    int32_t midi_fine_tune;     // +1636 cents
    int32_t midi_coarse_tune;   // +1640 semitones
    int32_t midi_trigger;       // +1644 0 attack, 1 release
    int32_t midi_keycents;      // +1648
    int32_t cue_pos[256];       // +1652 MAX_CUE_POINTS
    int32_t num_cues;           // +2676
    int32_t res_group;          // +2680
    int32_t res_offby;          // +2684
    int32_t res_future0;        // +2688
    int32_t res_future1;        // +2692
    uint32_t data;              // +2696 float** (garbage on save, ignored on load; hlf_Wave::data)
    float sys_pit_rng;          // +2700
    float vel_mod;              // +2704
    float vel_amp;              // +2708
    float glide_auto;           // +2712
    OldRtPar glide;             // +2716
    float flt_type;             // +2728
    float flt_kbd_trk;          // +2732
    float flt_vel_trk;          // +2736
    OldRtPar flt_cut_frq;       // +2740
    OldRtPar flt_res_amt;       // +2752
    OldRtPar amp_env_att;       // +2764
    OldRtPar amp_env_dec;       // +2776
    OldRtPar amp_env_sus;       // +2788
    OldRtPar amp_env_rel;       // +2800
    OldRtPar amp_env_amt;       // +2812
    float mod_lfo_syn;          // +2824
    OldRtPar mod_lfo_phs;       // +2828
    OldRtPar mod_lfo_rat;       // +2840
    OldRtPar mod_lfo_amp;       // +2852
    OldRtPar mod_lfo_cut;       // +2864
    OldRtPar mod_lfo_res;       // +2876
    OldRtPar mod_lfo_pit;       // +2888
    OldRtPar mod_env_att;       // +2900
    OldRtPar mod_env_dec;       // +2912
    OldRtPar mod_env_sus;       // +2924
    OldRtPar mod_env_rel;       // +2936
    OldRtPar mod_env_cut;       // +2948
    OldRtPar mod_env_pit;       // +2960
    OldRtPar efx_chr_lev;       // +2972
    OldRtPar efx_del_lev;       // +2984
    OldRtPar efx_rev_lev;       // +2996
};
static_assert(sizeof(OldZone) == 3008);
static_assert(offsetof(OldZone, num_channels) == 520 && offsetof(OldZone, num_samples) == 524);
static_assert(offsetof(OldZone, sample_rate) == 528 && offsetof(OldZone, mp_num_ticks) == 536);
static_assert(offsetof(OldZone, mp_gain) == 544 && offsetof(OldZone, loop_start) == 552);
static_assert(offsetof(OldZone, lo_input_range) == 568 && offsetof(OldZone, hi_input_range) == 1100);
static_assert(offsetof(OldZone, midi_root_key) == 1632 && offsetof(OldZone, midi_trigger) == 1644);
static_assert(offsetof(OldZone, num_cues) == 2676 && offsetof(OldZone, res_group) == 2680);
static_assert(offsetof(OldZone, data) == 2696 && offsetof(OldZone, sys_pit_rng) == 2700);
static_assert(offsetof(OldZone, flt_type) == 2728 && offsetof(OldZone, amp_env_amt) == 2812);
static_assert(offsetof(OldZone, mod_lfo_pit) == 2888 && offsetof(OldZone, efx_chr_lev) == 2972);

// Channel data: numSamples + 2 * PadFloats floats per channel, samples at +PadFloats.
inline constexpr int PadFloats = 256;

} // namespace med::hlcompat
