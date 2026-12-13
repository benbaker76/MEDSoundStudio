// Sun Microsystems' public-domain CCITT G.721 / G.723 ADPCM reference code
// (g72x.c, g721.c, g723_24.c, g723_40.c), as linked into MED.exe at
// 0x42F0E0..0x42FEF0. A clean port of the reference source with the same
// arithmetic (16-bit shorts, arithmetic shifts); predictor_pole, step_size
// and the tandem_adjust_* helpers were inlined by MSVC and have no address.
// Only linear coding (AUDIO_ENCODING_LINEAR = 3) is used by MED.
#pragma once

#include <cstdint>

namespace med {

constexpr int AUDIO_ENCODING_ULAW = 1;
constexpr int AUDIO_ENCODING_ALAW = 2;
constexpr int AUDIO_ENCODING_LINEAR = 3;

// struct g72x_state, 49 bytes (52 with padding) in MED.exe.
struct G72xState {
    int32_t yl;          // +0  locked (steady state) step size multiplier
    int16_t yu;          // +4  unlocked (non-steady state) step size multiplier
    int16_t dms;         // +6  short term energy estimate
    int16_t dml;         // +8  long term energy estimate
    int16_t ap;          // +10 linear weighting coefficient of yl and yu
    int16_t a[2];        // +12 pole predictor coefficients
    int16_t b[6];        // +16 zero predictor coefficients
    int16_t pk[2];       // +28 signs of previous two partially reconstructed signals
    int16_t dq[6];       // +32 previous 6 quantized differences (floating point format)
    int16_t sr[2];       // +44 previous 2 reconstructed signals (floating point format)
    char td;             // +48 delayed tone detect
};

// 0x42F0E0
int g72x_fmult(int an, int srn);
// 0x42F180
void g72x_init_state(G72xState* state);
// 0x42F1F0
int g72x_predictor_zero(G72xState* state);
// 0x42F2B0
int g72x_quantize(int d, int y, const int16_t* table, int size);
// 0x42F340
int g72x_reconstruct(int sign, int dqln, int y);
// 0x42F390
void g72x_update(int code_size, int y, int wi, int fi, int dq, int sr, int dqsez, G72xState* state);

// 0x42F890
int g721_encoder(int sl, int in_coding, G72xState* state);
// 0x42F9D0
int g721_decoder(int code, int out_coding, G72xState* state);
// 0x42FB30
int g723_24_encoder(int sl, int in_coding, G72xState* state);
// 0x42FC60
int g723_24_decoder(int code, int out_coding, G72xState* state);
// 0x42FDC0
int g723_40_encoder(int sl, int in_coding, G72xState* state);
// 0x42FEF0
int g723_40_decoder(int code, int out_coding, G72xState* state);

} // namespace med
