// medcli: libmed headless, for the golden checks against MED.exe.
//
//   medcli info   <song>                      sub-songs, blocks, sequences, instruments
//   medcli dump   <song>                      every block's cells as text (diffable)
//   medcli render <song> <out> [options]      MED's Record Song As Sample, to a file
//   medcli stems  <song> <out.wav> [options]   one file per track ("out - Track 01.wav"),
//                                             up to where the song repeats; --zip <file>
//   medcli save   <song> <out.med>            re-save as MMD3 (MED's File > Save)
//
// render options: --rate 11025|22050|44100|48000  --bits 8|16
//                 --format wav|aiff|maud|raw  --subsong N  --cfg <MED.cfg>
//                 --max-seconds N (stop a looping song; default 600)
//
// MED.cfg: --cfg, else the MED.cfg beside medcli, else MED's built-in
// defaults (Config::registerSchema).
#include <med/AppState.h>
#include <med/Config.h>
#include <med/Errors.h>
#include <med/Host.h>
#include <med/MmdSaver.h>
#include <med/Player.h>
#include <med/Song.h>
#include <med/SongLoader.h>
#include <med/SongRecorder.h>
#include <med/StoreZip.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

// Language strings are the host's; medcli has none, so messages say their id.
class CliHost : public med::Host {
public:
    med::MsgBoxResult messageBox(const std::string& text, const std::string& caption,
                                 med::MsgBoxButtons) override {
        std::fprintf(stderr, "[%s] %s\n", caption.c_str(), text.c_str());
        return med::MsgBoxResult::Ok;
    }
    void log(const std::string& text) override {
        if (verbose)
            std::fputs(text.c_str(), stderr);
    }
    bool verbose = false;
};

const char* const kNotes[] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};

std::string noteText(int n) {
    if (n == 0)
        return "---";
    if (n > 0x7F)
        return "^^^";   // note off / hold markers above the note range
    char buf[16];
    std::snprintf(buf, sizeof buf, "%s%d", kNotes[(n - 1) % 12], (n - 1) / 12 + 1);
    return buf;
}

void info(const med::Song& song) {
    std::printf("sub-songs: %zu\n", song.subSongs.size());
    for (size_t s = 0; s < song.subSongs.size(); ++s) {
        const med::SubSong& ss = *song.subSongs[s];
        std::printf("[%zu] \"%s\" tracks %d tempo %u tpl %u lpb %u bpm %u flags 0x%02X vol %u master %d\n", s,
                    ss.name.c_str(), ss.numTracks, ss.tempo.tempo, ss.tempo.ticksPerLine, ss.tempo.linesPerBeat,
                    ss.tempo.bpmMode, ss.flags, ss.songVolume, ss.masterVolume);
        std::printf("    blocks %zu:", ss.blocks.size());
        for (const auto& b : ss.blocks)
            std::printf(" %dx%dx%d", b->numLines, b->numTracks, b->numCmdPages);
        std::printf("\n    playseqs %zu, sections %zu:", ss.playSeqs.size(), ss.sections.size());
        for (int sec : ss.sections)
            std::printf(" %d", sec);
        std::printf("\n");
        for (size_t p = 0; p < ss.playSeqs.size(); ++p) {
            std::printf("    playseq %zu \"%s\":", p, ss.playSeqs[p]->name.c_str());
            for (const auto& e : ss.playSeqs[p]->entries)
                std::printf(e->type <= 0 ? " %d" : " (%d:%d)", e->value, e->type);
            std::printf("\n");
        }
    }
    for (int i = 0; i < med::MaxInstruments; ++i) {
        const med::Instrument& in = song.instruments[size_t(i)];
        const med::Sample* smp = song.samples[size_t(i)].get();
        const bool hasSample = smp && !smp->empty();
        if (in.name.empty() && !hasSample && in.type == med::InstrumentType::Sample)
            continue;
        std::printf("instr %02X type %d \"%s\" vol %d tr %d ft %d", i + 1, int(in.type), in.name.c_str(),
                    in.volume, in.transpose, in.fineTune);
        if (hasSample)
            std::printf(" sample %d frames %dch %dbit loop %d %d..%d", smp->length(), smp->numChannels(),
                        smp->is16Bit ? 16 : 8, smp->data->loop, smp->data->loopStart, smp->data->loopEnd);
        if (in.type == med::InstrumentType::Midi)
            std::printf(" midi ch %d prog %d bank %d port %d", in.midiChannel, in.midiProgram, in.midiBank,
                        in.outputPort);
        std::printf("\n");
    }
}

void dump(const med::Song& song) {
    for (size_t s = 0; s < song.subSongs.size(); ++s) {
        const med::SubSong& ss = *song.subSongs[s];
        for (size_t bi = 0; bi < ss.blocks.size(); ++bi) {
            med::Block& b = *ss.blocks[bi];
            std::printf("== sub-song %zu block %zu \"%s\" %d lines %d tracks %d pages\n", s, bi, b.name.c_str(),
                        b.numLines, b.numTracks, b.numCmdPages);
            for (int l = 0; l < b.numLines; ++l) {
                std::printf("%04d", l);
                for (int t = 0; t < b.numTracks; ++t) {
                    const med::NoteCell& n = b.note(l, t);
                    std::printf(" %s %02X", noteText(n.note).c_str(), n.instr);
                    for (int p = 0; p < b.numCmdPages; ++p) {
                        const med::CmdCell& c = b.cmd(p, l, t);
                        std::printf(" %02X%02X%02X", c.cmd, c.arg1, c.arg2);
                    }
                }
                std::printf("\n");
            }
        }
    }
}

const char* arg(int argc, char** argv, const char* name, const char* def) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0)
            return argv[i + 1];
    return def;
}

int usage() {
    std::fputs("usage: medcli info|dump <song>\n"
               "       medcli render <song> <out> [--rate N] [--bits 8|16] [--format wav|aiff|maud|raw]\n"
               "                     [--subsong N] [--cfg MED.cfg] [--max-seconds N]\n"
               "       medcli stems <song> <out.wav> [render's options] [--zip file]\n"
               "       medcli save <song> <out.med>\n", stderr);
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3)
        return usage();
    const std::string cmd = argv[1];
    static CliHost host;
    host.verbose = std::getenv("MEDCLI_VERBOSE") != nullptr;
    med::setHost(&host);

    try {
        med::Config::registerSchema();
        namespace fs = std::filesystem;
        fs::path cfg = arg(argc, argv, "--cfg", "");
        if (cfg.empty()) {
            std::error_code ec;
            const fs::path beside = fs::absolute(argv[0], ec).parent_path() / "MED.cfg";
            if (fs::exists(beside, ec))
                cfg = beside;
        }
        if (!cfg.empty())
            med::Config::loadFile(cfg.string());

        med::AppState& app = med::app();
        app.player = std::make_unique<med::Player>();
        app.curSong = med::SongLoader::loadSongFile(argv[2]);
        if (!app.curSong) {
            std::fprintf(stderr, "medcli: %s: not a song MED loads\n", argv[2]);
            return 1;
        }
        med::Song& song = *app.curSong;
        if (const char* sub = arg(argc, argv, "--subsong", nullptr))
            song.setCurrentSubSong(std::atoi(sub));

        if (cmd == "info") {
            info(song);
        } else if (cmd == "dump") {
            dump(song);
        } else if (cmd == "save") {
            if (argc < 4)
                return usage();
            med::MmdSaver::saveMMD3(song, argv[3], true, true, false, 0, 0);
        } else if (cmd == "render" || cmd == "stems") {
            if (argc < 4)
                return usage();
            med::RecordSettings rs;
            rs.mixRate = std::atoi(arg(argc, argv, "--rate", "44100"));
            rs.bits = std::atoi(arg(argc, argv, "--bits", "16"));
            const std::string fmt = arg(argc, argv, "--format", "wav");
            rs.format = fmt == "aiff" ? med::RecordFormat::Aiff
                      : fmt == "maud" ? med::RecordFormat::Maud
                      : fmt == "raw"  ? med::RecordFormat::Raw
                                      : med::RecordFormat::Wav;
            if (cmd == "stems") {
                med::StemRecording stems(*app.player, song, argv[3], rs);
                while (stems.step()) {
                }
                for (const fs::path& f : stems.files())
                    std::printf("%s\n", f.string().c_str());
                if (const char* zip = arg(argc, argv, "--zip", nullptr)) {
                    med::StoreZip z(zip);
                    for (const fs::path& f : stems.files())
                        z.add(f, f.filename().string());
                    z.finish();
                }
                std::printf("%zu of %d tracks\n", stems.files().size(), stems.trackCount());
                return 0;
            }
            const int maxSeconds = std::atoi(arg(argc, argv, "--max-seconds", "600"));
            med::RecordProgress last;
            const bool ok = med::recordSongToDisk(*app.player, song, argv[3], rs,
                [&](const med::RecordProgress& p) { last = p; return p.seconds < maxSeconds; });
            std::printf("%s: %u bytes, %d s\n", ok ? "rendered" : "nothing to record", last.bytesWritten,
                        last.seconds);
            if (!ok)
                return 1;
        } else {
            return usage();
        }
    } catch (const med::OM_Error& e) {
        std::fprintf(stderr, "medcli: %s\n", e.message().c_str());
        med::shutdown();
        return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "medcli: %s\n", e.what());
        med::shutdown();
        return 1;
    }
    med::shutdown();
    return 0;
}
