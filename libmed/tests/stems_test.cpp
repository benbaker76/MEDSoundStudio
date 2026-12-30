// Stem export (StemRecording): every track of a song to a file of its own.
// The files are equally long, end by themselves, and add up to the song's
// recording (but for rounding and clipping); the song is left as it was.
//
//   stems_test <song>
#include <med/AppState.h>
#include <med/Config.h>
#include <med/Errors.h>
#include <med/Host.h>
#include <med/Player.h>
#include <med/Song.h>
#include <med/SongLoader.h>
#include <med/SongRecorder.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    failures += !ok;
}

std::vector<int16_t> samples(const fs::path& wav)
{
    std::ifstream f(wav, std::ios::binary);
    std::vector<int16_t> s(size_t(fs::file_size(wav) - 44) / 2);
    f.seekg(44);
    f.read(reinterpret_cast<char*>(s.data()), std::streamsize(s.size() * 2));
    return s;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2)
        return 2;
    static med::Host host;
    med::setHost(&host);
    const fs::path dir = fs::temp_directory_path() / "med_stems_test";
    try {
        med::Config::registerSchema();
        med::AppState& app = med::app();
        app.player = std::make_unique<med::Player>();
        app.curSong = med::SongLoader::loadSongFile(argv[1]);
        if (!app.curSong)
            return 1;
        med::Song& song = *app.curSong;
        med::SubSong& ss = *song.curSubSong;
        fs::remove_all(dir);
        fs::create_directories(dir);

        // the first track is muted
        app.player->trackEnabled[0] = 0;
        const auto tempo = ss.tempo.tempo;
        const auto ticks = ss.tempo.ticksPerLine;
        const auto pan = ss.trackPan;
        ss.position.setBlockAndLine(1, 3);

        med::RecordSettings rs;
        std::vector<fs::path> files;
        {
            med::StemRecording stems(*app.player, song, dir / "s.wav", rs);
            while (stems.step()) {
            }
            files = stems.files();
        }
        check(files.size() > 1, "there are stems");
        check(!fs::exists(dir / "s - Track 01.wav"), "the muted track has none");
        check(ss.tempo.tempo == tempo && ss.tempo.ticksPerLine == ticks && ss.trackPan == pan &&
                  ss.position.block == 1 && ss.position.line == 3 && app.player->soloChannel == -1 &&
                  !app.player->stopAtRepeat,
              "the song and its position are as before");

        std::vector<int32_t> sum;
        std::vector<char> clipped;
        bool sameLength = true;
        for (const fs::path& f : files) {
            const auto s = samples(f);
            sameLength = sameLength && (sum.empty() || s.size() == sum.size());
            sum.resize(std::max(sum.size(), s.size()));
            clipped.resize(sum.size());
            for (size_t i = 0; i < s.size(); ++i) {
                sum[i] += s[i];
                clipped[i] |= std::abs(int(s[i])) >= 32767;
            }
        }
        check(sameLength, "the stems are equally long");

        med::recordSongToDisk(*app.player, song, dir / "full.wav", rs, [&](const med::RecordProgress& p) {
            return size_t(p.bytesWritten) < sum.size() * 2 + 44;
        });
        const auto full = samples(dir / "full.wav");
        check(full.size() >= sum.size(), "the song goes on (it repeats)");
        int worst = 0;
        for (size_t i = 0; i < std::min(full.size(), sum.size()); ++i)
            if (!clipped[i] && std::abs(int(full[i])) < 32767)
                worst = std::max(worst, std::abs(sum[i] - full[i]));
        std::printf("%zu stems, %zu samples, largest difference %d\n", files.size(), sum.size(), worst);
        check(worst <= 64, "the stems add up to the song");
    } catch (const med::OM_Error& e) {
        std::printf("FAILED: %s\n", e.message().c_str());
        ++failures;
    }
    fs::remove_all(dir);
    med::shutdown();
    return failures ? 1 : 0;
}
