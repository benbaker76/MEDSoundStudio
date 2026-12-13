// Sun Microsystems' public-domain G.721 / G.723 ADPCM reference code, as
// MED.exe linked it (only linear PCM in/out). Tables compared against
// MED.exe (0xD4F82C..0xD4F9B8): identical to the reference.
#include "Formats/G72x.h"

#include <cstdlib>

namespace med {

namespace {

// power2 (0xD4F82C)
constexpr int16_t kPower2[15] = {1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x2000, 0x4000};

// G.721 (0xD4F84C, 0xD4F85C, 0xD4F87C, 0xD4F89C)
constexpr int16_t kQtab721[7] = {-124, 80, 178, 246, 300, 349, 400};
constexpr int16_t kDqlntab721[16] = {-2048, 4, 135, 213, 273, 323, 373, 425, 425, 373, 323, 273, 213, 135, 4, -2048};
constexpr int16_t kWitab721[16] = {-12, 18, 41, 64, 112, 198, 355, 1122, 1122, 355, 198, 112, 64, 41, 18, -12};
constexpr int16_t kFitab721[16] = {0, 0, 0, 0x200, 0x200, 0x200, 0x600, 0xE00, 0xE00, 0x600, 0x200, 0x200, 0x200, 0, 0, 0};

// G.723 24 kbit/s (0xD4F8BC, 0xD4F8CC, 0xD4F8DC, 0xD4F8EC)
constexpr int16_t kDqlntab24[8] = {-2048, 135, 273, 373, 373, 273, 135, -2048};
constexpr int16_t kWitab24[8] = {-128, 960, 4384, 18624, 18624, 4384, 960, -128};
constexpr int16_t kFitab24[8] = {0, 0x200, 0x400, 0xE00, 0xE00, 0x400, 0x200, 0};
constexpr int16_t kQtab24[3] = {8, 218, 331};

// G.723 40 kbit/s (0xD4F8F8, 0xD4F938, 0xD4F978, 0xD4F9B8)
constexpr int16_t kDqlntab40[32] = {-2048, -66, 28, 104, 169, 224, 274, 318, 358, 395, 429, 459, 488, 514, 539, 566,
                                    566, 539, 514, 488, 459, 429, 395, 358, 318, 274, 224, 169, 104, 28, -66, -2048};
constexpr int16_t kWitab40[32] = {448, 448, 768, 1248, 1280, 1312, 1856, 3200, 4512, 5728, 7008, 8960, 11456, 14080, 16928, 22272,
                                  22272, 16928, 14080, 11456, 8960, 7008, 5728, 4512, 3200, 1856, 1312, 1280, 1248, 768, 448, 448};
constexpr int16_t kFitab40[32] = {0, 0, 0, 0, 0, 0x200, 0x200, 0x200, 0x200, 0x200, 0x400, 0x600, 0x800, 0xA00, 0xC00, 0xC00,
                                  0xC00, 0xC00, 0xA00, 0x800, 0x600, 0x400, 0x200, 0x200, 0x200, 0x200, 0x200, 0, 0, 0, 0, 0};
constexpr int16_t kQtab40[15] = {-122, -16, 68, 139, 198, 250, 298, 339, 378, 413, 445, 475, 502, 528, 553};

// quan(): index of the first table entry greater than val (inlined in MED).
int quan(int val, const int16_t* table, int size)
{
    int i;
    for (i = 0; i < size; ++i)
        if (val < *table++)
            break;
    return i;
}

// predictor_pole (inlined)
int predictorPole(G72xState* s)
{
    return g72x_fmult(s->a[1] >> 2, s->sr[1]) + g72x_fmult(s->a[0] >> 2, s->sr[0]);
}

// step_size (inlined)
int stepSize(G72xState* s)
{
    if (s->ap >= 256)
        return s->yu;
    int y = s->yl >> 6;
    const int dif = s->yu - y;
    const int al = s->ap >> 2;
    if (dif > 0)
        y += (dif * al) >> 6;
    else if (dif < 0)
        y += (dif * al + 0x3F) >> 6;
    return y;
}

} // namespace

// 0x42F0E0
int g72x_fmult(int an, int srn)
{
    const int16_t anmag = int16_t((an > 0) ? an : ((-an) & 0x1FFF));
    const int16_t anexp = int16_t(quan(anmag, kPower2, 15) - 6);
    const int16_t anmant = int16_t((anmag == 0) ? 32 : (anexp >= 0) ? anmag >> anexp : anmag << -anexp);
    const int16_t wanexp = int16_t(anexp + ((srn >> 6) & 0xF) - 13);
    const int16_t wanmant = int16_t((anmant * (srn & 077) + 0x30) >> 4);
    const int16_t retval = int16_t((wanexp >= 0) ? ((wanmant << wanexp) & 0x7FFF) : (wanmant >> -wanexp));
    return ((an ^ srn) < 0) ? -retval : retval;
}

// 0x42F180
void g72x_init_state(G72xState* state)
{
    state->yl = 34816;
    state->yu = 544;
    state->dms = 0;
    state->dml = 0;
    state->ap = 0;
    for (int cnta = 0; cnta < 2; ++cnta) {
        state->a[cnta] = 0;
        state->pk[cnta] = 0;
        state->sr[cnta] = 32;
    }
    for (int cnta = 0; cnta < 6; ++cnta) {
        state->b[cnta] = 0;
        state->dq[cnta] = 32;
    }
    state->td = 0;
}

// 0x42F1F0
int g72x_predictor_zero(G72xState* state)
{
    int sezi = g72x_fmult(state->b[0] >> 2, state->dq[0]);
    for (int i = 1; i < 6; ++i)
        sezi += g72x_fmult(state->b[i] >> 2, state->dq[i]);
    return sezi;
}

// 0x42F2B0
int g72x_quantize(int d, int y, const int16_t* table, int size)
{
    const int16_t dqm = int16_t(std::abs(d));
    const int16_t exp = int16_t(quan(dqm >> 1, kPower2, 15));
    const int16_t mant = int16_t(((dqm << 7) >> exp) & 0x7F);
    const int16_t dl = int16_t((exp << 7) + mant);
    const int16_t dln = int16_t(dl - (y >> 2));
    const int i = quan(dln, table, size);
    if (d < 0)
        return (size << 1) + 1 - i;
    if (i == 0)
        return (size << 1) + 1;
    return i;
}

// 0x42F340
int g72x_reconstruct(int sign, int dqln, int y)
{
    const int16_t dql = int16_t(dqln + (y >> 2));
    if (dql < 0)
        return sign ? -0x8000 : 0;
    const int16_t dex = int16_t((dql >> 7) & 15);
    const int16_t dqt = int16_t(128 + (dql & 127));
    const int16_t dq = int16_t((dqt << 7) >> (14 - dex));
    return sign ? (dq - 0x8000) : dq;
}

// 0x42F390
void g72x_update(int code_size, int y, int wi, int fi, int dq, int sr, int dqsez, G72xState* state)
{
    const int16_t pk0 = (dqsez < 0) ? 1 : 0;
    int16_t mag = int16_t(dq & 0x7FFF);

    const int16_t ylint = int16_t(state->yl >> 15);
    const int16_t ylfrac = int16_t((state->yl >> 10) & 0x1F);
    const int16_t thr1 = int16_t((32 + ylfrac) << ylint);
    const int16_t thr2 = int16_t((ylint > 9) ? 31 << 10 : thr1);
    const int16_t dqthr = int16_t((thr2 + (thr2 >> 1)) >> 1);
    char tr;
    if (state->td == 0)
        tr = 0;
    else if (mag <= dqthr)
        tr = 0;
    else
        tr = 1;

    state->yu = int16_t(y + ((wi - y) >> 5));
    if (state->yu < 544)
        state->yu = 544;
    else if (state->yu > 5120)
        state->yu = 5120;

    state->yl += state->yu + ((-state->yl) >> 6);

    int16_t a2p = 0;
    if (tr == 1) {
        state->a[0] = 0;
        state->a[1] = 0;
        for (int i = 0; i < 6; ++i)
            state->b[i] = 0;
    } else {
        const int16_t pks1 = int16_t(pk0 ^ state->pk[0]);

        a2p = int16_t(state->a[1] - (state->a[1] >> 7));
        if (dqsez != 0) {
            const int16_t fa1 = pks1 ? state->a[0] : int16_t(-state->a[0]);
            if (fa1 < -8191)
                a2p = int16_t(a2p - 0x100);
            else if (fa1 > 8191)
                a2p = int16_t(a2p + 0xFF);
            else
                a2p = int16_t(a2p + (fa1 >> 5));

            if (pk0 ^ state->pk[1]) {
                if (a2p <= -12160)
                    a2p = -12288;
                else if (a2p >= 12416)
                    a2p = 12288;
                else
                    a2p = int16_t(a2p - 0x80);
            } else if (a2p <= -12416) {
                a2p = -12288;
            } else if (a2p >= 12160) {
                a2p = 12288;
            } else {
                a2p = int16_t(a2p + 0x80);
            }
        }

        state->a[1] = a2p;

        state->a[0] = int16_t(state->a[0] - (state->a[0] >> 8));
        if (dqsez != 0) {
            if (pks1 == 0)
                state->a[0] = int16_t(state->a[0] + 192);
            else
                state->a[0] = int16_t(state->a[0] - 192);
        }

        const int16_t a1ul = int16_t(15360 - a2p);
        if (state->a[0] < -a1ul)
            state->a[0] = int16_t(-a1ul);
        else if (state->a[0] > a1ul)
            state->a[0] = a1ul;

        for (int cnt = 0; cnt < 6; ++cnt) {
            if (code_size == 5)
                state->b[cnt] = int16_t(state->b[cnt] - (state->b[cnt] >> 9));
            else
                state->b[cnt] = int16_t(state->b[cnt] - (state->b[cnt] >> 8));
            if (dq & 0x7FFF) {
                if ((dq ^ state->dq[cnt]) >= 0)
                    state->b[cnt] = int16_t(state->b[cnt] + 128);
                else
                    state->b[cnt] = int16_t(state->b[cnt] - 128);
            }
        }
    }

    for (int cnt = 5; cnt > 0; --cnt)
        state->dq[cnt] = state->dq[cnt - 1];
    if (mag == 0) {
        state->dq[0] = int16_t((dq >= 0) ? 0x20 : 0xFC20);
    } else {
        const int16_t exp = int16_t(quan(mag, kPower2, 15));
        state->dq[0] = int16_t((dq >= 0) ? (exp << 6) + ((mag << 6) >> exp)
                                         : (exp << 6) + ((mag << 6) >> exp) - 0x400);
    }

    state->sr[1] = state->sr[0];
    if (sr == 0) {
        state->sr[0] = 0x20;
    } else if (sr > 0) {
        const int16_t exp = int16_t(quan(sr, kPower2, 15));
        state->sr[0] = int16_t((exp << 6) + ((sr << 6) >> exp));
    } else if (sr > -32768) {
        mag = int16_t(-sr);
        const int16_t exp = int16_t(quan(mag, kPower2, 15));
        state->sr[0] = int16_t((exp << 6) + ((mag << 6) >> exp) - 0x400);
    } else {
        state->sr[0] = int16_t(-0x3E0);   // 0xFC20
    }

    state->pk[1] = state->pk[0];
    state->pk[0] = pk0;

    if (tr == 1)
        state->td = 0;
    else if (a2p < -11776)
        state->td = 1;
    else
        state->td = 0;

    state->dms = int16_t(state->dms + ((fi - state->dms) >> 5));
    state->dml = int16_t(state->dml + (((fi << 2) - state->dml) >> 7));

    if (tr == 1)
        state->ap = 256;
    else if (y < 1536)
        state->ap = int16_t(state->ap + ((0x200 - state->ap) >> 4));
    else if (state->td == 1)
        state->ap = int16_t(state->ap + ((0x200 - state->ap) >> 4));
    else if (std::abs((state->dms << 2) - state->dml) >= (state->dml >> 3))
        state->ap = int16_t(state->ap + ((0x200 - state->ap) >> 4));
    else
        state->ap = int16_t(state->ap + ((-state->ap) >> 4));
}

// 0x42F890
int g721_encoder(int sl, int in_coding, G72xState* state)
{
    if (in_coding != AUDIO_ENCODING_LINEAR)
        return -1;
    sl >>= 2;  // 14-bit dynamic range

    const int16_t sezi = int16_t(g72x_predictor_zero(state));
    const int16_t sez = int16_t(sezi >> 1);
    const int16_t se = int16_t((sezi + predictorPole(state)) >> 1);

    const int16_t d = int16_t(sl - se);

    const int16_t y = int16_t(stepSize(state));
    const int16_t i = int16_t(g72x_quantize(d, y, kQtab721, 7));

    const int16_t dq = int16_t(g72x_reconstruct(i & 8, kDqlntab721[i], y));

    const int16_t sr = int16_t((dq < 0) ? se - (dq & 0x3FFF) : se + dq);

    const int16_t dqsez = int16_t(sr + sez - se);

    g72x_update(4, y, kWitab721[i] << 5, kFitab721[i], dq, sr, dqsez, state);
    return i;
}

// 0x42F9D0
int g721_decoder(int i, int out_coding, G72xState* state)
{
    i &= 0x0F;
    const int16_t sezi = int16_t(g72x_predictor_zero(state));
    const int16_t sez = int16_t(sezi >> 1);
    const int16_t se = int16_t((sezi + predictorPole(state)) >> 1);

    const int16_t y = int16_t(stepSize(state));

    const int16_t dq = int16_t(g72x_reconstruct(i & 0x08, kDqlntab721[i], y));

    const int16_t sr = int16_t((dq < 0) ? (se - (dq & 0x3FFF)) : se + dq);

    const int16_t dqsez = int16_t(sr - se + sez);

    g72x_update(4, y, kWitab721[i] << 5, kFitab721[i], dq, sr, dqsez, state);

    if (out_coding == AUDIO_ENCODING_LINEAR)
        return sr << 2;  // sr was 14-bit dynamic range
    return -1;
}

// 0x42FB30
int g723_24_encoder(int sl, int in_coding, G72xState* state)
{
    if (in_coding != AUDIO_ENCODING_LINEAR)
        return -1;
    sl >>= 2;

    const int16_t sezi = int16_t(g72x_predictor_zero(state));
    const int16_t sez = int16_t(sezi >> 1);
    const int16_t se = int16_t((sezi + predictorPole(state)) >> 1);

    const int16_t d = int16_t(sl - se);

    const int16_t y = int16_t(stepSize(state));
    const int16_t i = int16_t(g72x_quantize(d, y, kQtab24, 3));
    const int16_t dq = int16_t(g72x_reconstruct(i & 4, kDqlntab24[i], y));

    const int16_t sr = int16_t((dq < 0) ? se - (dq & 0x3FFF) : se + dq);

    const int16_t dqsez = int16_t(sr + sez - se);

    g72x_update(3, y, kWitab24[i], kFitab24[i], dq, sr, dqsez, state);
    return i;
}

// 0x42FC60
int g723_24_decoder(int i, int out_coding, G72xState* state)
{
    i &= 0x07;
    const int16_t sezi = int16_t(g72x_predictor_zero(state));
    const int16_t sez = int16_t(sezi >> 1);
    const int16_t se = int16_t((sezi + predictorPole(state)) >> 1);

    const int16_t y = int16_t(stepSize(state));
    const int16_t dq = int16_t(g72x_reconstruct(i & 0x04, kDqlntab24[i], y));

    const int16_t sr = int16_t((dq < 0) ? (se - (dq & 0x3FFF)) : (se + dq));

    const int16_t dqsez = int16_t(sr - se + sez);

    g72x_update(3, y, kWitab24[i], kFitab24[i], dq, sr, dqsez, state);

    if (out_coding == AUDIO_ENCODING_LINEAR)
        return sr << 2;
    return -1;
}

// 0x42FDC0
int g723_40_encoder(int sl, int in_coding, G72xState* state)
{
    if (in_coding != AUDIO_ENCODING_LINEAR)
        return -1;
    sl >>= 2;

    const int16_t sezi = int16_t(g72x_predictor_zero(state));
    const int16_t sez = int16_t(sezi >> 1);
    const int16_t se = int16_t((sezi + predictorPole(state)) >> 1);

    const int16_t d = int16_t(sl - se);

    const int16_t y = int16_t(stepSize(state));
    const int16_t i = int16_t(g72x_quantize(d, y, kQtab40, 15));

    const int16_t dq = int16_t(g72x_reconstruct(i & 0x10, kDqlntab40[i], y));

    const int16_t sr = int16_t((dq < 0) ? se - (dq & 0x7FFF) : se + dq);

    const int16_t dqsez = int16_t(sr + sez - se);

    g72x_update(5, y, kWitab40[i], kFitab40[i], dq, sr, dqsez, state);
    return i;
}

// 0x42FEF0
int g723_40_decoder(int i, int out_coding, G72xState* state)
{
    i &= 0x1F;
    const int16_t sezi = int16_t(g72x_predictor_zero(state));
    const int16_t sez = int16_t(sezi >> 1);
    const int16_t se = int16_t((sezi + predictorPole(state)) >> 1);

    const int16_t y = int16_t(stepSize(state));
    const int16_t dq = int16_t(g72x_reconstruct(i & 0x10, kDqlntab40[i], y));

    const int16_t sr = int16_t((dq < 0) ? (se - (dq & 0x7FFF)) : (se + dq));

    const int16_t dqsez = int16_t(sr - se + sez);

    g72x_update(5, y, kWitab40[i], kFitab40[i], dq, sr, dqsez, state);

    if (out_coding == AUDIO_ENCODING_LINEAR)
        return sr << 2;
    return -1;
}

} // namespace med
