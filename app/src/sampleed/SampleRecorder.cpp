#include "sampleed/SampleRecorder.h"

#include "LangStrings.h"
#include "dialogs/Dialog.h"

#include <med/Config.h>
#include <med/Host.h>
#include <med/Sample.h>

#include <SDL3/SDL.h>

#include <chrono>

namespace sampleed {

namespace {

// MED's progress window (DIALOG 135: text 1183, bar 1184, Abort), as
// ProgressDisplay (0x4907F0) showed it for recordSample.
class RecordProgress : public ui::Dialog {
public:
    explicit RecordProgress(SampleRecorder* rec) : ui::Dialog(135), rec_(rec) {}
    void SetPercent(int pct) { SetPos(1184, pct); }
    void Detach() { rec_ = nullptr; }

protected:
    void OnInit() override
    {
        SetText(1183, strings::Get(407));
        SetRange(1184, 0, 100);
        SetPos(1184, 0);
    }
    void OnCommand(int id, int code) override
    {
        if (id == ui::IDCANCEL && code == ui::BN_CLICKED) {
            SampleRecorder* r = rec_;
            rec_ = nullptr;
            End(ui::IDCANCEL);
            if (r)
                r->Abort();
        }
    }

private:
    SampleRecorder* rec_;
};

RecordProgress* progress() { return ui::OpenDialogAs<RecordProgress>(135); }

std::vector<SDL_AudioDeviceID> recordingDevices()
{
    std::vector<SDL_AudioDeviceID> ids;
    int n = 0;
    if (SDL_AudioDeviceID* list = SDL_GetAudioRecordingDevices(&n)) {
        ids.assign(list, list + n);
        SDL_free(list);
    }
    return ids;
}

} // namespace

SampleRecorder::SampleRecorder(med::Sample& target, int device, int rate, std::function<void()> finished)
    : target_(target), device_(device), rate_(rate), finished_(std::move(finished))
{
}

SampleRecorder::~SampleRecorder()
{
    timer_.stop();
    if (stream_)
        SDL_DestroyAudioStream(stream_);
    if (RecordProgress* p = progress()) {
        p->Detach();
        p->End(ui::IDCANCEL);
    }
}

// 0x49AAF0's device part: WAVEFORMATEX 16-bit PCM with the sample's
// channels at the rate, waveInOpen(device - 1), the buffers queued, waveInStart.
bool SampleRecorder::Start()
{
    if (!SDL_WasInit(SDL_INIT_AUDIO))
        SDL_InitSubSystem(SDL_INIT_AUDIO);
    const int channels = target_.numChannels() == 2 ? 2 : 1;
    SDL_AudioSpec spec{SDL_AUDIO_S16, channels, rate_};
    SDL_AudioDeviceID dev = SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
    const std::vector<SDL_AudioDeviceID> ids = recordingDevices();
    if (device_ > 0 && size_t(device_ - 1) < ids.size())
        dev = ids[size_t(device_ - 1)];
    stream_ = SDL_OpenAudioDeviceStream(dev, &spec, nullptr, nullptr);
    if (!stream_) {
        // MED threw OM_Error_Kottonen with the MMRESULT: the device's error text
        med::host().messageBox(SDL_GetError(), med::loadStr(284), med::MsgBoxButtons::Ok);
        return false;
    }
    writer_ = std::make_unique<med::SampleRecordWriter>(target_, med::Config::getValue(1944));
    buffer_.assign(size_t(writer_->framesPerBuffer()) * size_t(channels), 0);
    SDL_ResumeAudioStreamDevice(stream_);
    auto dlg = std::make_unique<RecordProgress>(this);
    ui::Dialog::Show(std::move(dlg));
    med::host().pushStatus(strings::Get(407));   // ScopedStatusText
    timer_.start(slint::TimerMode::Repeated, std::chrono::milliseconds(20), [this] { poll(); });
    return true;
}

// sampleRecordWaveInProc's WIM_DATA per full buffer; the loop ends when the
// sample is full (ProgressDisplay::update with 100 * written / length).
void SampleRecorder::poll()
{
    if (done_ || !stream_ || !writer_)
        return;
    const int bytes = int(buffer_.size() * sizeof(int16_t));
    while (writer_->remaining() > 0 && SDL_GetAudioStreamAvailable(stream_) >= bytes) {
        if (SDL_GetAudioStreamData(stream_, buffer_.data(), bytes) != bytes)
            break;
        writer_->write(buffer_.data());
    }
    if (RecordProgress* p = progress()) {
        const int len = target_.length();
        p->SetPercent(len ? int((100u * unsigned(writer_->writePos())) / unsigned(len)) : 100);
    }
    if (writer_->remaining() <= 0)
        finish();
}

void SampleRecorder::Abort()
{
    finish();
}

// waveInReset / waveInClose, then recordSample's tail (the caller's callback).
void SampleRecorder::finish()
{
    if (done_)
        return;
    done_ = true;
    timer_.stop();
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    med::host().popStatus();
    if (RecordProgress* p = progress()) {
        p->Detach();
        p->End(ui::IDOK);
    }
    if (finished_)
        finished_();
}

// 0x493B40: waveInGetDevCaps for WAVE_MAPPER (-1) and every device.
std::vector<std::string> SampleRecorder::DeviceNames()
{
    if (!SDL_WasInit(SDL_INIT_AUDIO))
        SDL_InitSubSystem(SDL_INIT_AUDIO);
    std::vector<std::string> names{"Default recording device"};
    for (SDL_AudioDeviceID id : recordingDevices()) {
        const char* n = SDL_GetAudioDeviceName(id);
        names.emplace_back(n ? n : "?");
    }
    return names;
}

} // namespace sampleed
