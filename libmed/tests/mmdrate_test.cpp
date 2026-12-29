// An instrument's default rate through a song save and load. MED stored it
// only as the nearest note (44100 Hz came back as 44701); the port adds the
// exact rate to InstrExt.
//
// Usage: mmdrate_test [song.med]   (also round-trips that song, with its
//                                   used rates set to 44100)
#include "med/AppState.h"
#include "med/Config.h"
#include "med/Host.h"
#include "med/MmdFormat.h"
#include "med/MmdSaver.h"
#include "med/Player.h"
#include "med/Song.h"
#include "med/SongLoader.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect(const char* what, long long got, long long want)
{
    if (got != want) {
        std::printf("FAIL %s: %lld, expected %lld\n", what, got, want);
        ++g_failures;
    }
}

using Bytes = std::vector<uint8_t>;

Bytes readFile(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}

void writeFile(const std::string& path, const Bytes& b)
{
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

uint32_t be32(const Bytes& b, size_t o)
{
    return uint32_t(b[o]) << 24 | uint32_t(b[o + 1]) << 16 | uint32_t(b[o + 2]) << 8 | b[o + 3];
}

} // namespace

int main(int argc, char** argv)
{
    static med::Host host;
    med::setHost(&host);
    med::Config::registerSchema();
    med::AppState& app = med::app();
    app.player = std::make_unique<med::Player>();

    const std::string path = (std::filesystem::temp_directory_path() / "mmdrate_test.med").string();
    const int rates[] = {44100, 22050, 11025, 48000, 32000, 8363, 44701, 96000, 0};
    const size_t count = std::size(rates);

    app.curSong = std::make_unique<med::Song>();
    for (size_t i = 0; i < count; ++i) {
        app.curSong->instruments[i].setName("rate " + std::to_string(rates[i]));
        app.curSong->instruments[i].setDefaultFreq(rates[i]);
        app.curSong->instruments[i].setMidiBank(int(i) + 5);
    }
    med::MmdSaver::saveMMD3(*app.curSong, path, true, true, false, 0, 0);
    {
        auto s = med::SongLoader::loadSongFile(path);
        for (size_t i = 0; i < count; ++i) {
            expect("rate", s->instruments[i].defaultFreq, rates[i]);
            expect("MIDI bank", s->instruments[i].midiBank, int(i) + 5);
            expect("name", s->instruments[i].name == "rate " + std::to_string(rates[i]), 1);
        }
    }

    // The entries as another program would leave them: a changed note wins
    // over a stale rate, and a 24-byte entry gives the note's rate, as in MED.
    const Bytes saved = readFile(path);
    const size_t exp = be32(saved, 32);
    const size_t ext = be32(saved, exp + 4);
    expect("entry size", saved[exp + 10] << 8 | saved[exp + 11], 28);
    expect("note of 44100 Hz", saved[ext + 4], 66);
    {
        Bytes b = saved;
        b[ext + 4] = 54;
        writeFile(path, b);
        expect("edited note", med::SongLoader::loadSongFile(path)->instruments[0].defaultFreq, 22350);
    }
    {
        Bytes b = saved;
        for (size_t i = 0; i < count; ++i)   // close the entries up to 24 bytes
            for (size_t k = 0; k < 24; ++k)
                b[ext + i * 24 + k] = saved[ext + i * 28 + k];
        b[exp + 11] = 24;
        writeFile(path, b);
        auto s = med::SongLoader::loadSongFile(path);
        expect("MED's own entry", s->instruments[0].defaultFreq, 44701);
        expect("MED's own entry, MIDI bank", s->instruments[3].midiBank, 8);
    }

    if (argc > 1) {
        app.curSong = med::SongLoader::loadSongFile(argv[1]);
        std::vector<int> want;
        for (auto& ins : app.curSong->instruments) {
            if (ins.defaultFreq) {
                std::printf("%-20s %d Hz\n", ins.name.c_str(), ins.defaultFreq);
                ins.setDefaultFreq(44100);
            }
            want.push_back(ins.defaultFreq);
        }
        med::MmdSaver::saveMMD3(*app.curSong, path, true, true, false, 0, 0);
        auto s = med::SongLoader::loadSongFile(path);
        for (size_t i = 0; i < want.size(); ++i) {
            expect("song rate", s->instruments[i].defaultFreq, want[i]);
            const med::Sample* a = app.curSong->instruments[i].sample();
            const med::Sample* b = s->instruments[i].sample();
            expect("song sample length", b ? b->length() : 0, a ? a->length() : 0);
        }
        if (argc > 2)
            std::filesystem::copy_file(path, argv[2], std::filesystem::copy_options::overwrite_existing);
    }
    std::filesystem::remove(path);
    std::printf(g_failures ? "%d failure(s)\n" : "PASS\n", g_failures);
    return g_failures != 0;
}
