// MIDI clock in through a real MIDI loopback port (loopMIDI on Windows, the
// IAC bus on macOS) and the real audio device: a thread plays a sequencer
// into the port, MED's RtMidi input feeds libmed, and the SDL device paces
// the player as in the program. Silent (an empty song), no window.
//
//   midiport_test list
//   midiport_test run  <port name part>             the measured test
//   midiport_test send <port name part>             only the sequencer, for
//                                                   a MED running beside it
//   midiport_test cfg  <port name part> <MED.cfg>   a config that follows it
//
// A line's time is when the program expects it to be heard: its frame on
// the audio clock (the median over the whole playback) plus
// AudioDevice::LatencyMs. What the speakers add beyond that is not measured.
#include "audio/AudioDevice.h"
#include "midi/RtMidiDevices.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/MidiIn.h>
#include <med/MidiSync.h>
#include <med/Player.h>
#include <med/Song.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

using med::MidiSync;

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

struct Run {
    std::vector<uint64_t> lineFrames;
    std::vector<double> offsets;     // callback time - frame / rate
    std::vector<double> latencies;
};
std::vector<Run> g_runs;   // under songLock

// The player, noting the frame each line begins on.
class TestPlayer : public med::Player {
public:
    void doTick() override
    {
        const int before = playPos.line;
        med::Player::doTick();
        if (playing && playPos.line != before && !g_runs.empty())
            g_runs.back().lineFrames.push_back(renderedFrames + framesMixed);
    }
};

struct Section {
    const char* name;
    size_t first;       // its first clock in g_clocks
    size_t stepClock;   // clocks to a sudden tempo step, 0: none
};
std::vector<double> g_clocks;   // when each was sent
std::vector<Section> g_sections;
std::atomic<bool> g_done{false};

void at(double t)
{
    const double left = t - MidiSync::nowSeconds();
    if (left > 0)
        SDL_DelayPrecise(Uint64(left * 1e9));
}

void sequencer(med::IMidiOutPort& out)
{
    double t = MidiSync::nowSeconds() + 0.5;
    auto clocks = [&](double bpm, int n) {
        for (int i = 0; i < n; i++, t += 60.0 / (24.0 * bpm)) {
            at(t);
            g_clocks.push_back(MidiSync::nowSeconds());
            out.sendShort(0xF8);
        }
    };
    clocks(140, 48);   // the clock already runs, as most sequencers send it
    g_sections.push_back({"start, 140 BPM then 100", g_clocks.size(), 24 * 16});
    out.sendShort(0xFA);
    clocks(140, 24 * 16);
    clocks(100, 24 * 8);
    out.sendShort(0xFC);
    clocks(100, 24);
    out.sendShort(0xF2 | (16 << 8));   // sixteenth 16 = line 16
    clocks(100, 24);
    g_sections.push_back({"continue from line 16, 100 BPM", g_clocks.size(), 0});
    out.sendShort(0xFB);
    clocks(100, 24 * 8);
    out.sendShort(0xFC);
    t += 1.5;                          // gear that sends clock only while it plays
    g_sections.push_back({"start with no clock before it, 174 BPM", g_clocks.size(), 0});
    at(t - 0.005);
    out.sendShort(0xFA);
    clocks(174, 24 * 16);
    out.sendShort(0xFC);
    at(t + 0.5);
    g_done = true;
}

int find(const std::vector<std::string>& names, const std::string& part)
{
    for (size_t i = 0; i < names.size(); i++)
        if (names[i].find(part) != std::string::npos)
            return int(i);
    return -1;
}

int run(int inPort, med::IMidiOutPort& out)
{
    med::AppState& app = med::app();
    med::Config::set(med::cfg::MIDISettingsInputPort, inPort, false);
    med::Config::set(med::cfg::MIDISettingsFollowClock, 1, false);
    app.player = std::make_unique<TestPlayer>();
    app.curSong = std::make_unique<med::Song>();
    med::Song* song = app.curSong.get();
    med::Player& p = *app.player;
    app.midiIn->setActive(true);

    const int rate = 44100;
    audio::AudioDevice dev;
    if (!dev.Open("", rate, 2, -32, [&](uint8_t* samples, int frames) {
            p.setOutputLatencyMs(dev.LatencyMs());
            std::lock_guard<std::recursive_mutex> g(app.songLock);
            if (p.playing && !g_runs.empty()) {
                g_runs.back().offsets.push_back(MidiSync::nowSeconds() - double(p.renderedFrames) / rate);
                g_runs.back().latencies.push_back(dev.LatencyMs());
            }
            p.render(reinterpret_cast<float*>(samples), unsigned(frames));
        })) {
        std::printf("no audio device\n");
        return 1;
    }
    std::printf("audio: %s\n", SDL_GetCurrentAudioDriver());

    bool ok = true;
    auto check = [&](bool c, const std::string& what) {
        std::printf("%s: %s\n", c ? "ok" : "FAIL", what.c_str());
        ok = ok && c;
    };
    std::vector<int> firstLines;
    int stops = 0;
    std::thread seq([&] { sequencer(out); });
    while (!g_done) {
        std::vector<std::pair<int, intptr_t>> q;
        {
            std::lock_guard<std::mutex> g(g_host.lock);
            q.swap(g_host.queue);
        }
        for (auto [kind, pos] : q) {   // as mainwin's midiTransport
            const auto k = MidiSync::Transport(kind);
            std::lock_guard<std::recursive_mutex> g(app.songLock);
            if (k == MidiSync::Transport::Start || k == MidiSync::Transport::Continue) {
                g_runs.push_back({});
                med::midiSync().armPhase();
                if (k == MidiSync::Transport::Start)
                    p.play(song, false, false, true, false);
                else
                    p.playFromPosition(song);
                firstLines.push_back(p.playPos.line);
            } else if (k == MidiSync::Transport::Stop) {
                p.stop();
                ++stops;
            } else {
                med::PlayPosition pp;
                pp = song->curSubSong->position;
                pp.command(0);
                for (intptr_t i = 0; i < pos; i++)   // 4 lines a beat: a line a sixteenth
                    pp.advanceLine(nullptr);
                song->curSubSong->setPosition(pp);
            }
        }
        SDL_Delay(4);   // the program's loop: up to a frame
    }
    seq.join();
    dev.Close();
    app.midiIn->setActive(false);

    check(g_runs.size() == 3 && stops == 3, "three playbacks, three stops");
    check(firstLines == std::vector<int>({0, 16, 0}), "they begin at lines 0, 16, 0");
    for (size_t r = 0; r < g_runs.size() && r < g_sections.size(); r++) {
        Run& run = g_runs[r];
        const Section& s = g_sections[r];
        if (run.offsets.empty())
            continue;
        std::sort(run.offsets.begin(), run.offsets.end());
        const double offset = run.offsets[run.offsets.size() / 2];
        std::sort(run.latencies.begin(), run.latencies.end());
        const double latency = run.latencies[run.latencies.size() / 2];
        std::printf("%s\n   device latency %.0f ms (%.0f..%.0f), callback spread %.1f ms, %zu lines\n   first lines (ms):",
                    s.name, latency, run.latencies.front(), run.latencies.back(),
                    (run.offsets.back() - run.offsets.front()) * 1000, run.lineFrames.size());
        double maxErr = 0, sum = 0, maxStep = 0;
        int n = 0;
        const size_t next = r + 1 < g_sections.size() ? g_sections[r + 1].first : g_clocks.size();
        for (size_t i = 0; i < run.lineFrames.size(); i++) {
            const size_t c = s.first + i * 6;
            if (c >= next)
                break;
            const double heard = offset + double(run.lineFrames[i]) / rate + latency / 1000;
            const double err = (heard - g_clocks[c]) * 1000;
            if (i < 12)
                std::printf(" %+.1f", err);
            const size_t step = s.stepClock / 6;
            if (step && i >= step && i < step + 4)
                maxStep = std::max(maxStep, std::abs(err));   // a beat to settle again
            else if (i >= 8) {
                maxErr = std::max(maxErr, std::abs(err));
                sum += err;
                ++n;
            }
        }
        std::printf("\n   after 2 beats: mean %+.2f ms, max %.2f ms over %d lines", n ? sum / n : 0, maxErr, n);
        if (s.stepClock)
            std::printf("; the beat after the tempo step: max %.1f ms", maxStep);
        std::printf("\n");
        check(n > 16 && maxErr < 10, std::string(s.name) + ": within 10 ms");
    }
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!SDL_Init(SDL_INIT_AUDIO))
        return 1;
    med::setHost(&g_host);
    med::Config::registerSchema();
    midi::RtMidiDevices devs;
    med::setMidiDevices(&devs);
    med::app().midiIn = std::make_unique<med::MidiIn>();
    const std::string cmd = argc > 1 ? argv[1] : "list";
    if (cmd == "list" || argc < 3) {
        for (const auto& n : devs.OutNames())
            std::printf("out: %s\n", n.c_str());
        for (const auto& n : devs.InNames())
            std::printf("in:  %s\n", n.c_str());
        return 0;
    }
    const int in = find(devs.InNames(), argv[2]), outId = find(devs.OutNames(), argv[2]);
    if (in < 0 || outId < 0) {
        std::printf("no port \"%s\"\n", argv[2]);
        return 1;
    }
    if (cmd == "cfg" && argc > 3) {
        med::Config::set(med::cfg::MIDISettingsInputPort, in, false);
        med::Config::set(med::cfg::MIDISettingsFollowClock, 1, false);
        med::Config::saveFile(argv[3]);
        return 0;
    }
    auto out = devs.openOut(outId);
    if (!out) {
        std::printf("cannot open the output\n");
        return 1;
    }
    if (cmd == "send") {
        sequencer(*out);
        return 0;
    }
    const int rc = run(in, *out);
    med::shutdown();
    return rc;
}
