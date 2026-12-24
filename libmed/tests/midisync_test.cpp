// MIDI clock in (MidiSync), in real time: a thread plays a MIDI sequencer
// into MidiIn (start, clock at 140 BPM then 100 BPM with a little jitter,
// stop, song position, continue) while the main thread renders a default
// song (tempo 125, 6 ticks a line, 4 lines a beat: a line is 6 clocks) as
// an audio device would, at the device's pace. Every line's start is
// compared with the clock it should fall on.
#include "med/AppState.h"
#include "med/Config.h"
#include "med/Host.h"
#include "med/MidiIn.h"
#include "med/MidiSync.h"
#include "med/Player.h"
#include "med/Song.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {

using med::MidiSync;

// What the program's main window does with MainMsg::MidiTransport, queued
// for the main thread.
class TestHost : public med::Host {
public:
    void notify(med::MainMsg msg, uintptr_t w, intptr_t l) override
    {
        if (msg != med::MainMsg::MidiTransport)
            return;
        std::lock_guard<std::mutex> g(lock);
        queue.push_back({int(w), l});
    }
    std::mutex lock;
    std::vector<std::pair<int, intptr_t>> queue;
};

TestHost g_host;

constexpr unsigned Rate = 44100;
constexpr unsigned Chunk = 32;   // frames a render (0.7 ms: the line times' resolution)

// the sequencer's clock times (seconds, MidiSync::nowSeconds), per run
std::mutex g_clockLock;
std::vector<double> g_clocks;
size_t g_startAt = 0, g_continueAt = 0;   // the first clock after FA / FB

void sequencer(med::MidiIn& in, double t0)
{
    auto at = [](double t) {
        while (MidiSync::nowSeconds() < t)
            std::this_thread::sleep_for(std::chrono::microseconds(200));
    };
    unsigned seed = 1;
    auto jitter = [&] {   // +-0.5 ms
        seed = seed * 1103515245u + 12345u;
        return (double((seed >> 16) & 0x7FFF) / 32767.0 - 0.5) * 0.001;
    };
    auto clocks = [&](double& t, double bpm, int n) {
        const double iv = 60.0 / (24.0 * bpm);
        for (int i = 0; i < n; i++, t += iv) {
            at(t + jitter());
            {
                std::lock_guard<std::mutex> g(g_clockLock);
                g_clocks.push_back(MidiSync::nowSeconds());
            }
            in.onShortMsg(0xF8);
        }
    };
    double t = t0;
    // a clock is running before the start (as most sequencers send it)
    clocks(t, 140, 48);
    g_startAt = g_clocks.size();
    in.onShortMsg(0xFA);                   // start
    clocks(t, 140, 24 * 16);               // 16 beats at 140
    clocks(t, 100, 24 * 8);                // 8 at 100
    in.onShortMsg(0xFC);                   // stop
    clocks(t, 100, 24);
    in.onShortMsg(0xF2 | (16 << 8));       // song position: 16 sixteenths
    clocks(t, 100, 24);
    g_continueAt = g_clocks.size();
    in.onShortMsg(0xFB);                   // continue
    clocks(t, 100, 24 * 8);
    in.onShortMsg(0xFC);
}

struct Run {
    int firstLine = -1;
    std::vector<double> lineTimes;   // when each line was heard
};

} // namespace

int main()
{
    med::setHost(&g_host);
    med::Config::registerSchema();
    med::Config::set(med::cfg::MIDISettingsFollowClock, 1, false);
    if (!med::midiSync().enabled()) {
        std::printf("FAIL: config 2713 did not enable the follower\n");
        return 1;
    }
    med::AppState& app = med::app();
    app.player = std::make_unique<med::Player>();
    app.curSong = std::make_unique<med::Song>();
    med::Song* song = app.curSong.get();
    med::Player& p = *app.player;
    med::MidiIn in;

    const double t0 = MidiSync::nowSeconds() + 0.2;
    std::thread seq(sequencer, std::ref(in), t0);

    std::vector<Run> runs;
    std::vector<float> buf(Chunk * 2);
    bool wasPlaying = false;
    int lastLine = -1;
    int stops = 0;
    double audioStart = -1;
    uint64_t frames = 0;
    const double end = t0 + 19.5;
    while (MidiSync::nowSeconds() < end) {
        // the main window's part
        std::vector<std::pair<int, intptr_t>> q;
        {
            std::lock_guard<std::mutex> g(g_host.lock);
            q.swap(g_host.queue);
        }
        for (auto [kind, pos] : q) {
            switch (MidiSync::Transport(kind)) {
            case MidiSync::Transport::Start:
                med::midiSync().armPhase();
                p.play(song, false, false, true, false);
                break;
            case MidiSync::Transport::Continue:
                med::midiSync().armPhase();
                p.playFromPosition(song);
                break;
            case MidiSync::Transport::Stop:
                p.stop();
                ++stops;
                break;
            case MidiSync::Transport::SongPosition: {
                med::SubSong* ss = song->curSubSong;
                const int64_t lines = int64_t(pos) * 6 * ss->tempo.linesPerBeat / 4 / ss->tempo.ticksPerLine;
                med::PlayPosition pp;
                pp = ss->position;
                pp.command(0);
                for (int64_t i = 0; i < lines; i++)
                    pp.advanceLine(nullptr);
                ss->setPosition(pp);
                break;
            }
            }
        }
        if (p.playing && !wasPlaying) {
            runs.push_back({});
            lastLine = -1;
            audioStart = MidiSync::nowSeconds();
            frames = 0;
        }
        wasPlaying = p.playing;
        if (!p.playing) {
            std::this_thread::sleep_for(std::chrono::microseconds(300));
            continue;
        }
        // an audio device's pace: this chunk is due now
        const double due = audioStart + double(frames) / Rate;
        while (MidiSync::nowSeconds() < due)
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        p.render(buf.data(), Chunk);
        const int line = p.playPos.line;
        if (line != lastLine) {
            Run& r = runs.back();
            if (r.firstLine < 0)
                r.firstLine = line;
            // the line began inside this chunk: its middle
            r.lineTimes.push_back(audioStart + (double(frames) + Chunk / 2.0) / Rate);
            lastLine = line;
        }
        frames += Chunk;
    }
    seq.join();

    bool ok = true;
    auto check = [&](bool c, const char* what) {
        std::printf("%s: %s\n", c ? "ok" : "FAIL", what);
        ok = ok && c;
    };
    check(runs.size() == 2, "two playbacks (start, continue)");
    check(stops == 2, "two stops");
    if (runs.size() == 2) {
        // playPos is the next line once a line has begun
        check(runs[0].firstLine - 1 == 0, "start plays from line 0");
        std::printf("   continue began at line %d\n", runs[1].firstLine - 1);
        check(runs[1].firstLine - 1 == 16, "song position 16 sixteenths + continue plays from line 16");
    }
    // each line against the clock it falls on (a line is 6 clocks); the
    // first two beats settle
    auto phase = [&](const Run& r, size_t firstClock, const char* name, int stepLine) {
        std::lock_guard<std::mutex> g(g_clockLock);
        bool stepOk = true;
        double maxErr = 0, sumErr = 0;
        int n = 0;
        std::printf("   %s: line error against the clock (ms):", name);
        for (size_t i = 0; i < r.lineTimes.size(); i++) {
            const size_t c = firstClock + i * 6;
            if (c >= g_clocks.size())
                break;
            const double err = (r.lineTimes[i] - g_clocks[c]) * 1000;
            if (i < 10 || (i >= 62 && i < 70))
                std::printf(" %+.1f", err);
            // a sudden tempo step (start run, line 64): the tick before
            // it was timed before the slower clock arrived; within 10 ms
            if (stepLine >= 0 && i >= size_t(stepLine) && i < size_t(stepLine) + 2) {
                stepOk = stepOk && std::abs(err) < 10.0;
                continue;
            }
            if (i >= 8) {
                maxErr = std::max(maxErr, std::abs(err));
                sumErr += err;
                ++n;
            }
        }
        std::printf("\n   %s settled: %d lines, mean %+.2f ms, max %.2f ms\n", name, n, n ? sumErr / n : 0.0, maxErr);
        return n > 20 && maxErr < 3.0 && stepOk;
    };
    if (runs.size() == 2) {
        check(phase(runs[0], g_startAt, "start (140 BPM, 100 from line 64)", 64), "start run within 3 ms of the clock (10 ms at the tempo step)");
        check(phase(runs[1], g_continueAt, "continue (100 BPM)", -1), "continue run within 3 ms of the clock");
        check(runs[0].lineTimes.size() >= 95 && runs[0].lineTimes.size() <= 97, "start run played the clock's 96 lines");
    }
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
