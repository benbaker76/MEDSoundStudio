// Following MIDI clock from the input port (the port's own). See MidiSync.h.
#include "med/MidiSync.h"

#include "med/Config.h"
#include "med/Host.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace med {

namespace {
constexpr double MaxInterval = 0.25;   // a clock: below 10 BPM is no clock
constexpr double ClockTimeout = 0.5;   // no clock for this long: not following
constexpr double PhaseGain = 0.5;      // the share of a tick's error put right at once
constexpr double MaxStretch = 0.25;    // a tick at most this much longer / shorter
} // namespace

MidiSync& midiSync()
{
    static MidiSync s;
    return s;
}

double MidiSync::nowSeconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void MidiSync::setEnabled(bool on)
{
    enabled_.store(on, std::memory_order_relaxed);
    if (!on) {
        std::lock_guard<std::mutex> g(lock_);
        started_ = false;
        clocksSinceStart_ = -1;
        phaseClock_ = -1;
    }
}

void MidiSync::onMessage(uint32_t msg, double now)
{
    if (!enabled())
        return;
    const uint8_t status = uint8_t(msg);
    switch (status) {
    case 0xF8: {
        std::unique_lock<std::mutex> g(lock_);
        if (lastClockTime_ >= 0) {
            const double iv = now - lastClockTime_;
            // a gap (the clock stopped and came back) or a jump in tempo
            // starts the average again
            if (iv <= 0 || iv > MaxInterval || (interval_ > 0 && (iv > 3 * interval_ || iv * 3 < interval_)))
                numIntervals_ = nextInterval_ = 0;
            // a step in tempo: three clocks in a row more than 8% off the
            // average, the same way, and the average starts from them
            const int dir = interval_ > 0 ? (iv > interval_ * 1.08 ? 1 : iv < interval_ / 1.08 ? -1 : 0) : 0;
            offRun_ = dir != 0 && dir == offDir_ ? offRun_ + 1 : (dir != 0 ? 1 : 0);
            offDir_ = dir;
            if (offRun_ >= 3) {
                double recent[2];
                for (int i = 0; i < 2; i++)
                    recent[i] = intervals_[(nextInterval_ + Window - 2 + i) % Window];
                numIntervals_ = nextInterval_ = 0;
                for (int i = 0; i < 2; i++)
                    intervals_[nextInterval_++] = recent[i];
                numIntervals_ = 2;
                offRun_ = 0;
            }
            if (iv > 0 && iv <= MaxInterval) {
                intervals_[nextInterval_] = iv;
                nextInterval_ = (nextInterval_ + 1) % Window;
                numIntervals_ = std::min(numIntervals_ + 1, Window);
            }
            double sum = 0;
            for (int i = 0; i < numIntervals_; i++)
                sum += intervals_[i];
            interval_ = numIntervals_ ? sum / numIntervals_ : 0;
        }
        lastClockTime_ = now;
        Transport go = Transport(0);
        if (started_) {
            ++clocksSinceStart_;
            phaseClock_ = clocksSinceStart_;
            phaseClockTime_ = now;
            // the spec: playback begins on the first clock after the start
            if (clocksSinceStart_ == 0) {
                go = pending_;
                pending_ = Transport(0);
            }
        }
        g.unlock();
        if (go != Transport(0))
            host().notify(MainMsg::MidiTransport, uintptr_t(go), 0);
        return;
    }
    case 0xFA:   // start
    case 0xFB: { // continue
        {
            std::lock_guard<std::mutex> g(lock_);
            started_ = true;
            clocksSinceStart_ = -1;   // the next clock is the first beat's
            phaseClock_ = -1;
            // played on that clock (F8 above)
            pending_ = status == 0xFA ? Transport::Start : Transport::Continue;
        }
        return;
    }
    case 0xFC: { // stop
        {
            std::lock_guard<std::mutex> g(lock_);
            started_ = false;
            clocksSinceStart_ = -1;
            phaseClock_ = -1;
            pending_ = Transport(0);
        }
        host().notify(MainMsg::MidiTransport, uintptr_t(Transport::Stop), 0);
        return;
    }
    case 0xF2: { // song position: sixteenths, 14 bits
        const intptr_t pos = intptr_t(((msg >> 8) & 0x7F) | (((msg >> 16) & 0x7F) << 7));
        host().notify(MainMsg::MidiTransport, uintptr_t(Transport::SongPosition), pos);
        return;
    }
    default:
        return;
    }
}

void MidiSync::armPhase()
{
    armed_.store(true, std::memory_order_relaxed);
}

void MidiSync::onPlaybackStart()
{
    std::lock_guard<std::mutex> g(lock_);
    locked_ = armed_.exchange(false, std::memory_order_relaxed);
    ticks_ = 0;
    tickFrac_ = 0;
    haveOffset_ = false;
}

void MidiSync::noteRender(uint64_t frame, uint32_t rate, double now)
{
    if (!rate || !enabled())
        return;
    std::lock_guard<std::mutex> g(lock_);
    const double off = now - double(frame) / rate;
    // the device asks at an even rate, give or take its scheduling: smooth
    // that out (and start again after a stall)
    if (!haveOffset_ || std::abs(off - timeOffset_) > 0.25) {
        timeOffset_ = off;
        haveOffset_ = true;
    } else {
        timeOffset_ += 0.05 * (off - timeOffset_);
    }
}

bool MidiSync::tickFrames(uint64_t frame, uint32_t rate, int linesPerBeat, double latencySec, uint32_t& frames)
{
    if (!enabled() || !rate)
        return false;
    std::lock_guard<std::mutex> g(lock_);
    const int64_t tick = ticks_++;
    const double now = nowSeconds();
    if (interval_ <= 0 || lastClockTime_ < 0 || now - lastClockTime_ > ClockTimeout)
        return false;   // no clock arriving: the song's own tempo
    const double ticksPerClock = std::max(1, linesPerBeat) / 4.0;
    const double nominal = interval_ / ticksPerClock * rate;
    double len = nominal;
    if (locked_ && phaseClock_ >= 0 && haveOffset_) {
        // where the next tick's clock falls, and when this tick is heard
        const double nextClock = double(tick + 1) / ticksPerClock;
        const double due = phaseClockTime_ + (nextClock - double(phaseClock_)) * interval_;
        const double heard = timeOffset_ + double(frame) / rate + latencySec;
        const double want = (due - heard) * rate;
        len = nominal + PhaseGain * (want - nominal);
        len = std::clamp(len, nominal * (1 - MaxStretch), nominal * (1 + MaxStretch));
    }
    tickFrac_ += len;
    const double whole = std::floor(tickFrac_);
    tickFrac_ -= whole;
    frames = uint32_t(std::max(1.0, whole));
    return true;
}

double MidiSync::bpm(double now) const
{
    std::lock_guard<std::mutex> g(lock_);
    if (interval_ <= 0 || lastClockTime_ < 0 || now - lastClockTime_ > ClockTimeout)
        return 0;
    return 60.0 / (24.0 * interval_);
}

void cfgMidiFollowClock(ConfigEntry* e)
{
    midiSync().setEnabled(e->value != 0);
}

} // namespace med
