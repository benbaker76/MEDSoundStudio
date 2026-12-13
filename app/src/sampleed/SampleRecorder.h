// The device half of SampleEdWin::recordSample (0x49AAF0) and its waveIn
// callback sampleRecordWaveInProc (0x496C50): MED opened the waveIn device
// (16-bit, the sample's channels, the chosen rate), kept two buffers of
// Config 1944 frames queued and waited, a progress window (string 407,
// Abort) open, until the sample was full. Here an SDL3 recording stream is
// polled by a timer; each full buffer goes to libmed's SampleRecordWriter
// (the callback's copy), and the progress window is MED's DIALOG 135.
#pragma once

#include <med/SampleOps.h>

#include <slint.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

struct SDL_AudioStream;

namespace sampleed {

class SampleRecorder {
public:
    // device: SEDRecordDlg's combo index (0 = MED's WAVE_MAPPER, the default device).
    SampleRecorder(med::Sample& target, int device, int rate, std::function<void()> finished);
    ~SampleRecorder();

    bool Start();
    // The progress window's Abort (ProgressDisplay::update returned true).
    void Abort();

    // SEDRecordDlg::fillDeviceCombo (0x493B40): the devices' names, the default first.
    static std::vector<std::string> DeviceNames();

private:
    void poll();
    void finish();

    med::Sample& target_;
    int device_;
    int rate_;
    std::function<void()> finished_;
    std::unique_ptr<med::SampleRecordWriter> writer_;
    SDL_AudioStream* stream_ = nullptr;
    slint::Timer timer_;
    std::vector<int16_t> buffer_;
    bool done_ = false;
};

} // namespace sampleed
