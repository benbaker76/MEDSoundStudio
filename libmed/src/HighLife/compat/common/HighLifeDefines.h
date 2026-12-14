// HighLifeDefines.h: a reconstruction. Every upstream HighLife source
// includes it, but third_party/highlife (AlbertJean/highlife @ f5bc66b) does
// not have it (nor HighLifeBank/Program/Zone/Sample.cpp, sbSoundBuf.h,
// sbFileName, sbTrace or hiir, which Highlife.vcproj lists). The constants
// are the ones MED.exe's HighLife build was compiled with, read off its code:
//
//   NUM_PROGRAMS 128, NUM_PARAMETERS 256   AudioEffectX(.., 128, 256) in the
//                                          CHighLife ctor 0x40D280
//   MAX_POLYPHONY 32                       the voice loops (32 x 3200 bytes at
//                                          CHighLife+17496), e.g. 0x416850
//   MAX_BUFFER_SIZE 4096, NUM_OUTPUTS 2    the mix / fx buffer pairs are
//                                          16384 bytes apart (+812856 ..)
//   MAX_BLOCK_EVENTS 1024                  midi_event[] +780080 .. count
//                                          +812848 (32-byte VstMidiEvents)
//   MAX_CHO_SIZE 4096                      CFxFlanger buffers: 0x4000 bytes
//   MAX_DEL_SIZE 65536                     CFxDelay buffers: 0x10000 floats
//   MAX_CHAN_NUM 2                         stereo samples at most
#pragma once

#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "windows.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <math.h>

#include "public.sdk/source/vst2.x/audioeffectx.h"
#include "public.sdk/source/vst2.x/aeffeditor.h"

#if !defined(_WIN32) && !defined(__int64)
#define __int64 long long
#endif
#ifndef GWL_USERDATA
#define GWL_USERDATA GWLP_USERDATA   // 64-bit Windows headers only have the LP form
#endif

#include "jxstream.h"
#include "DDSPGuiMenu.h"
#include "DDSPPhaser.h"
#include "DDSPGuiFileDialog.h"
#include "DDSPRiffWave.h"

#define NUM_PROGRAMS 128
#define NUM_PARAMETERS 256
#define NUM_OUTPUTS 2
#define MAX_POLYPHONY 32
#define MAX_BUFFER_SIZE 4096
#define MAX_BLOCK_EVENTS 1024
#define MAX_CHAN_NUM 2
#define MAX_CHO_SIZE 4096
#define MAX_DEL_SIZE 65536

#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif

// sbTrace.h (missing upstream): debug tracing, compiled out.
#define TRACE(x) ((void)0)
#define TRACE1(x) ((void)0)

// hiir (Laurent de Soras' half-band filters, missing upstream): Highlife.h
// names hiir::Downsampler2xFpu<8> in a typedef no compiled code uses.
namespace hiir {
template <int NC>
class Downsampler2xFpu {
};
}

float get_lfo_rate(float const ws);

#include "sbFileName.h"
