#include "dialogs/song/RecSampleDlg.h"

#include "App.h"
#include "FileDialogs.h"
#include "LangStrings.h"
#include "dialogs/MessageBox.h"
#include "mainwin/SongFileState.h"
#include "platform/Web.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Errors.h>
#include <med/Player.h>
#include <med/SongRecorder.h>
#include <med/StoreZip.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <thread>
#include <vector>

namespace song {

namespace {

std::string g_recFilePath;                   // g_recFilePath (FileReq at 0xDC5F08)
std::atomic<uint32_t> g_recBytesWritten{0};  // 0xDC8730
std::atomic<int32_t> g_recSeconds{0};        // 0xDC8738
std::atomic<bool> g_recStopRequested{false}; // 0xDC8734
// 1307's enabled state: off from onInitDialog until a recording started
// (the DialogManager's refreshes would otherwise enable it).
bool g_stopEnabled = false;

// Record Stems (the port's): every track to a file of its own.
constexpr int kRecordStems = 3002;
std::atomic<int> g_stem{0};        // 1-based, 0: not recording stems
std::atomic<int> g_stemCount{0};

struct Recording {
    bool stems = false;
    std::vector<std::filesystem::path> files;    // the finished stems
#ifdef __EMSCRIPTEN__
    std::unique_ptr<med::StemRecording> stemSteps;
    std::unique_ptr<med::SongRecording> steps;   // rendered from the timer: no threads
    std::string file;                            // in the virtual file system, downloaded when done
    std::chrono::steady_clock::time_point due;   // when the next block may be rendered
    std::chrono::microseconds blockTime{0};
#endif
    std::thread thread;
    std::atomic<bool> done{false};
    std::string error;
    std::unique_ptr<slint::Timer> timer;
};
std::unique_ptr<Recording> g_rec;

// A block of the stems, and the counters.
bool StemStep(med::StemRecording& stems)
{
    const bool more = stems.step();
    const med::RecordProgress p = stems.progress();
    g_recBytesWritten = p.bytesWritten;
    g_recSeconds = p.seconds;
    g_stem = std::min(stems.trackIndex() + 1, stems.trackCount());
    return more;
}

#ifdef __EMSCRIPTEN__
// The recording's name: the browser downloads it, so a typed folder means
// nothing ("C:\\stems\\kick.wav" is kick.wav).
void KeepFileName(std::string& path)
{
    path.erase(0, path.find_last_of("/\\") + 1);
}

// One .zip, as a browser asks before a page may download several files.
void DownloadStems(const std::vector<std::filesystem::path>& files, const std::string& name)
{
    const std::string zip = "/tmp/" + std::filesystem::path(name).stem().string() + " stems.zip";
    std::error_code ec;
    try {
        med::StoreZip z(zip);
        for (const auto& f : files) {
            z.add(f, f.filename().string());
            std::filesystem::remove(f, ec);   // it is held in memory
        }
        z.finish();
        web::Download(zip);   // copies it at once
    } catch (...) {
        for (const auto& f : files)
            std::filesystem::remove(f, ec);
        std::filesystem::remove(zip, ec);
        throw;
    }
    std::filesystem::remove(zip, ec);
}

// Renders for a part of the timer's interval, so the page stays alive.
void RenderSteps(Recording& rec)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(40);
    try {
        bool more = true;
        if (rec.stemSteps) {   // as fast as it goes: it ends by itself
            while (more && !g_recStopRequested && std::chrono::steady_clock::now() < until)
                more = StemStep(*rec.stemSteps);
            if (more && !g_recStopRequested)
                return;
            rec.files = rec.stemSteps->files();
            rec.stemSteps.reset();
            rec.done = true;
            return;
        }
        for (auto now = std::chrono::steady_clock::now(); more && !g_recStopRequested && now < until && now >= rec.due;
             now = std::chrono::steady_clock::now()) {
            more = rec.steps->step();
            rec.due += rec.blockTime;
        }
        g_recBytesWritten = rec.steps->progress().bytesWritten;
        g_recSeconds = rec.steps->progress().seconds;
        if (more && !g_recStopRequested)
            return;
        rec.steps->finish();
    } catch (const med::OM_Error& e) {
        rec.error = e.message();
    } catch (const std::exception& e) {
        rec.error = e.what();
    }
    rec.steps.reset();   // closes the file
    if (rec.stemSteps) {
        rec.files = rec.stemSteps->files();
        rec.stemSteps.reset();
    }
    rec.done = true;
}
#endif

// FileReq::addDefaultExtension (FileReq type 14: the sample formats' extensions).
void AddDefaultExtension(std::string& path)
{
    if (path.empty() || std::filesystem::path(path).has_extension())
        return;
    static const char* const ext[] = {".wav", ".aiff", ".maud", ".raw"};
    const int f = med::Config::getValue(2300);
    path += ext[f >= 0 && f < 4 ? f : 0];
}

} // namespace

// 0x4908C0: modal (MDialog's modal flag 1)
RecSampleDlg::RecSampleDlg() : CtrlDescDialog(147, {})
{
    table_ = Table();
}

RecSampleDlg::~RecSampleDlg()
{
    if (g_rec) {
        g_recStopRequested = true;
        if (g_rec->thread.joinable())
            g_rec->thread.join();
        g_rec.reset();
        TheApp().audio.Pause(false);
    }
}

// 0x4908E0
void RecSampleDlg::OnInit()
{
    CtrlDescDialog::OnInit();
    g_stopEnabled = false;
    Enable(1307, false);
    g_recBytesWritten = 0;
    g_recSeconds = 0;
    if (med::app().player)
        med::app().player->stop();
}

void RecSampleDlg::OnStop()
{
    g_recStopRequested = true;
}

void RecSampleDlg::OnCommand(int id, int code)
{
    // no closing while the worker renders (MED's loop kept the dialog busy)
    if ((id == ui::IDOK || id == ui::IDCANCEL) && g_rec)
        return;
    CtrlDescDialog::OnCommand(id, code);
}

void RecSampleDlg::EnableControls(bool on)
{
    for (const CtrlDesc& d : table_)
        Enable(d.id, on);
    Enable(ui::IDOK, on);
}

// 0x4909C0: Save As (text 458), then the counters reset.
void RecSampleDlg::ChooseFile(std::function<void()> then)
{
#ifdef __EMSCRIPTEN__
    // No folder to choose in the browser: named after the song, downloaded
    // when the recording is done.
    const std::string song = mainwin::SongFile().fileName;
    g_recFilePath = song.empty() ? std::string("Untitled") : std::filesystem::path(song).stem().string();
    AddDefaultExtension(g_recFilePath);
    g_recSeconds = 0;
    g_recBytesWritten = 0;
    for (int id : {1309, 1310, 1301})
        RefreshEverywhere(id);
    if (then)
        then();
    return;
#endif
    files::Save({{strings::Get(462), "wav"}, {strings::Get(463), "aiff;aif"}, {strings::Get(464), "maud"},
                 {strings::Get(465), "raw"}},
                g_recFilePath.empty() ? std::string("Untitled.wav") : g_recFilePath,
                [then](const std::string& path) {
                    if (path.empty())
                        return;
                    g_recFilePath = path;
                    g_recSeconds = 0;
                    g_recBytesWritten = 0;
                    AddDefaultExtension(g_recFilePath);
                    RefreshEverywhere(1309);
                    RefreshEverywhere(1310);
                    RefreshEverywhere(1301);
                    if (then)
                        then();
                });
}

// The port's: Record Stems.
void RecSampleDlg::RecordStems()
{
    if (!CurSubSong() || !med::app().player || g_rec)
        return;
    if (g_recFilePath.empty()) {
        ChooseFile([] {
            if (RecSampleDlg* d = ui::OpenDialogAs<RecSampleDlg>(147))
                d->RecordStems();
        });
        return;
    }
    const auto files = med::StemRecording::plan(*med::app().player, *med::app().curSong, g_recFilePath);
    if (files.empty()) {
        ui::MessageBox("There is nothing to record: every track is muted or has no notes.", strings::Get(282),
                       ui::MB_OK | ui::MB_ICONEXCLAMATION);
        return;
    }
#ifndef __EMSCRIPTEN__
    // The Save As dialog asked about the name given, not about the stems'.
    std::error_code ec;
    const auto n = std::count_if(files.begin(), files.end(),
                                 [&ec](const std::filesystem::path& f) { return std::filesystem::exists(f, ec); });
    if (n > 0) {
        ui::MessageBox(std::to_string(n) + (n == 1 ? " of the stem files already exists" : " of the stem files already exist") +
                           " (\"" + files.front().filename().string() + "\" ...).\n\nReplace?",
                       "Record Stems", ui::MB_YESNO | ui::MB_ICONQUESTION, [](int r) {
                           if (r != ui::IDYES)
                               return;
                           if (RecSampleDlg* d = ui::OpenDialogAs<RecSampleDlg>(147))
                               d->StartRecording(true, 0, true);
                       });
        return;
    }
#endif
    StartRecording(true, 0, true);
}

void RecSampleDlg::Record(bool song, int fromCursor)
{
    if (!med::app().curSong || !med::app().player)
        return;
    if (g_recFilePath.empty()) {   // !g_recFileChosen: choose first
        ChooseFile([song, fromCursor] {
            if (RecSampleDlg* d = ui::OpenDialogAs<RecSampleDlg>(147))
                d->StartRecording(song, fromCursor);
        });
        return;
    }
    StartRecording(song, fromCursor);
}

// 0x4911C0 recordToDisk, the dialog half
void RecSampleDlg::StartRecording(bool song, int fromCursor, bool stems)
{
    if (g_rec)
        return;
    EnableControls(false);
    g_stopEnabled = true;
    for (int id : {1308, 1309, 1310, 1311, 1312, 1307})
        Enable(id, true);

    med::RecordSettings s;
    s.format = med::RecordFormat(med::Config::getValue(2300));
    s.bits = med::Config::getValue(1505) ? 16 : 8;
    s.mixRate = med::Config::getMixRateHz();
    s.fromCursor = !song;   // Player::play's blockMode (MED: arg == 0)
    s.playMode = fromCursor;
#ifdef __EMSCRIPTEN__
    KeepFileName(g_recFilePath);
    if (g_recFilePath.empty())
        g_recFilePath = "Untitled";
    AddDefaultExtension(g_recFilePath);
    RefreshEverywhere(1301);
    const std::filesystem::path path = "/tmp/" + g_recFilePath;
#else
    const std::filesystem::path path = g_recFilePath;
#endif
    g_recStopRequested = false;
    g_recBytesWritten = 0;
    g_recSeconds = 0;

    TheApp().audio.Pause(true);
    g_rec = std::make_unique<Recording>();
    Recording* rec = g_rec.get();
    rec->stems = stems;
    g_stem = stems ? 1 : 0;
    g_stemCount = 0;
    if (stems)
        g_stemCount = int(med::StemRecording::plan(*med::app().player, *med::app().curSong, path).size());
    RefreshControl(kRecordStems);
#ifdef __EMSCRIPTEN__
    rec->file = path.string();
    // MED's pacing (as the thread's below): most songs loop until STOP.
    const bool stereo = CurSubSong() && (CurSubSong()->flags & 4);
    const int speed = med::Config::getValue(2301);
    rec->blockTime = std::chrono::microseconds(
        0x186A0000LL * 1000 / ((long long)s.mixRate * (speed > 0 ? speed : 100) * (stereo ? 2 : 1)));
    rec->due = std::chrono::steady_clock::now();
    try {
        if (stems)
            rec->stemSteps = std::make_unique<med::StemRecording>(*med::app().player, *med::app().curSong, path, s);
        else
            rec->steps = std::make_unique<med::SongRecording>(*med::app().player, *med::app().curSong, path, s);
    } catch (const med::OM_Error& e) {
        rec->error = e.message();
        rec->done = true;
    }
    constexpr std::chrono::milliseconds interval(50);
#else
    constexpr std::chrono::milliseconds interval(100);
    rec->thread = std::thread([rec, s, path] {
        try {
            med::Song& songRef = *med::app().curSong;
            if (rec->stems) {   // not paced: it ends by itself
                med::StemRecording st(*med::app().player, songRef, path, s);
                try {
                    while (!g_recStopRequested && StemStep(st))
                        std::this_thread::yield();   // the song lock is the UI's too
                } catch (const med::OM_Error& e) {
                    rec->error = e.message();
                }
                rec->files = st.files();
                rec->done = true;
                return;
            }
            const bool stereo = songRef.curSubSong && (songRef.curSubSong->flags & 4);
            med::recordSongToDisk(*med::app().player, songRef, path, s, [&](const med::RecordProgress& p) {
                g_recBytesWritten = p.bytesWritten;
                g_recSeconds = p.seconds;
                // MED's pacing: Sleep(409600000 / (rate * speed% * (stereo + 1)))
                const int speed = med::Config::getValue(2301);
                const long long div = (long long)s.mixRate * (speed > 0 ? speed : 100) * (stereo ? 2 : 1);
                if (div > 0)
                    std::this_thread::sleep_for(std::chrono::milliseconds(0x186A0000LL / div));
                return !g_recStopRequested.load();
            });
        } catch (const med::OM_Error& e) {
            rec->error = e.message();
        } catch (const std::exception& e) {
            rec->error = e.what();
        }
        rec->done = true;
    });
#endif
    rec->timer = std::make_unique<slint::Timer>();
    rec->timer->start(slint::TimerMode::Repeated, interval, [] {
#ifdef __EMSCRIPTEN__
        if (g_rec && (g_rec->steps || g_rec->stemSteps))
            RenderSteps(*g_rec);
#endif
        if (g_rec && g_rec->stems)
            RefreshEverywhere(kRecordStems);
        RefreshEverywhere(1309);
        RefreshEverywhere(1310);
        if (g_rec && g_rec->done)
            if (RecSampleDlg* d = ui::OpenDialogAs<RecSampleDlg>(147))
                d->Finished();
    });
}

void RecSampleDlg::Finished()
{
    if (!g_rec)
        return;
    if (g_rec->thread.joinable())
        g_rec->thread.join();
    std::string err = g_rec->error;
    const bool stems = g_rec->stems;
    const size_t numStems = g_rec->files.size();
    g_stem = 0;
#ifdef __EMSCRIPTEN__
    if (stems) {
        try {
            if (numStems)
                DownloadStems(g_rec->files, g_recFilePath);
        } catch (const med::OM_Error& e) {
            err = e.message();
        } catch (const std::exception& e) {
            err = e.what();
        }
    } else {
        if (err.empty())
            web::Download(g_rec->file);   // copies it at once
        std::error_code ec;
        std::filesystem::remove(g_rec->file, ec);
    }
#endif
    g_rec->timer->stop();
    // the timer's callback is running: free it later
    std::shared_ptr<Recording> old(g_rec.release());
    slint::invoke_from_event_loop([old] {});
    if (med::app().player)
        med::app().player->stop();
    TheApp().audio.Pause(false);
    RefreshAll();
    EnableControls(true);   // 0x452640(147, true) after recordToDisk
    if (!err.empty())
        ui::MessageBox(err, strings::Get(282), ui::MB_OK | ui::MB_ICONERROR);
    else if (stems)
        ReportStems(numStems);
}

// What Record Stems did, with what it left out.
void RecSampleDlg::ReportStems(size_t count)
{
    auto tracks = [](int n) { return std::to_string(n) + (n == 1 ? " track" : " tracks"); };
    std::string t = g_recStopRequested ? "Stopped. " : "";
    t += count ? tracks(int(count)) + " recorded, each to a file of its own." : std::string("No track was recorded.");
    const int silent = g_stemCount - int(count);
    if (!g_recStopRequested && silent > 0)
        t += "\n" + tracks(silent) + " made no sound and " + (silent == 1 ? "was" : "were") + " left out.";
    int muted = 0;
    if (const med::SubSong* ss = CurSubSong())
        for (int i = 0; i < ss->numTracks && med::app().player; i++)
            muted += !med::app().player->isTrackEnabled(i);
    if (muted)
        t += "\n" + tracks(muted) + (muted == 1 ? " is" : " are") + " muted and left out.";
    ui::MessageBox(t, "Record Stems", ui::MB_OK | ui::MB_ICONINFORMATION);
}

std::vector<CtrlDesc> RecSampleDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    t.push_back(CtrlDesc::Button(1300, [this] { ChooseFile({}); }));   // 0x490A50

    // 1301 the file (getFileName 0x490A60 / FileReq::setPath 0x490A70)
    d.id = 1301;
    d.type = CtrlString;
    d.getText = [](bool* en) {
        *en = true;
        return g_recFilePath;
    };
    d.setText = [](const std::string& s) { g_recFilePath = s; };
    t.push_back(d);

    // 1302 the format, MED.cfg 2300 (init fillFormatCombo 0x490A80: texts 462..465)
    d = CtrlDesc::Config(1302, CtrlCombo, 2300);
    d.init = [this] { SetItems(1302, {strings::Get(462), strings::Get(463), strings::Get(464), strings::Get(465)}); };
    t.push_back(d);

    t.push_back(CtrlDesc::Button(1303, [this] { Record(true, 0); }));    // 0x491900 Record Song
    t.push_back(CtrlDesc::Button(1304, [this] { Record(true, 1); }));    // 0x491930 Continue Song
    t.push_back(CtrlDesc::Button(1306, [this] { Record(false, 0); }));   // 0x491960 Record Block
    t.push_back(CtrlDesc::Button(1305, [this] { Record(false, 1); }));   // 0x491990 Continue Block
    // the port's; shows which track is being recorded
    t.push_back(CtrlDesc::Button(kRecordStems, [this] { RecordStems(); }, [this](bool* en) {
        *en = !g_rec;
        SetText(kRecordStems, g_stem ? "Track " + std::to_string(g_stem) + " of " + std::to_string(g_stemCount)
                                     : std::string("Record Stems"));
        return 0;
    }));
    t.push_back(CtrlDesc::Button(1307, OnStop, [](bool* en) {             // onStop2 0x490B40
        *en = g_stopEnabled;
        return 0;
    }));

    // 1308 "%s %ld-bit, %ld Hz" (459; 413 Mono / 414 Stereo) (0x490B50)
    d = {};
    d.id = 1308;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        *en = true;
        med::SubSong* ss = CurSubSong();
        if (!ss)
            return {};
        char buf[50];
        std::snprintf(buf, sizeof buf, strings::Get(459).c_str(), strings::Get((ss->flags & 4) ? 414 : 413).c_str(),
                      long(med::Config::getValue(1505) ? 16 : 8), long(med::Config::getMixRateHz()));
        return buf;
    };
    t.push_back(d);
    // 1309 "%ld:%02ld" (0x490BD0)
    d = {};
    d.id = 1309;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        *en = true;
        const uint32_t s = uint32_t(g_recSeconds.load());
        char buf[16];
        std::snprintf(buf, sizeof buf, "%ld:%02ld", long(s / 60), long(s % 60));
        return buf;
    };
    t.push_back(d);
    // 1310 "%ld bytes" (461) (0x490C10)
    d = {};
    d.id = 1310;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        *en = true;
        char buf[32];
        std::snprintf(buf, sizeof buf, strings::Get(461).c_str(), long(g_recBytesWritten.load()));
        return buf;
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Config(1311, CtrlSigned, 2301));
    t.push_back(CtrlDesc::Spin(1312));
    return t;
}

} // namespace song
