// File > Open Demo Song (the port's): the songs listed in demos/demos.txt
// beside the program (app/data/demos, copied there by the build), one
// "file<TAB>menu title" a line; '#' starts a comment. Each entry is command
// DemoCommand + its index (Commands.demo-songs in the menu). Files the list
// names that are not there are left out of the menu.
//
// On the web the list and the songs are fetched from demos/ beside the page
// into the virtual file system (/tmp/demos) and opened from there.
#include "App.h"
#include "Commands.h"
#include "mainwin/OctaMEDApp.h"
#include "ui/Startup.h"

#include <med/Paths.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace mainwin {

namespace {

constexpr int DemoCommand = 28800;   // tools/gen_ui.py DEMO_COMMAND
constexpr int MaxDemos = 32;

struct Demo {
    std::string file;
    std::string title;
};
std::vector<Demo> g_demos;

std::filesystem::path DemoDir()
{
#ifdef __EMSCRIPTEN__
    return "/tmp/demos";
#else
    return med::getExecutableDir() / "demos";
#endif
}

// Reads the list; on the desktop only the songs that are there.
void ReadList(const std::filesystem::path& list, bool checkFiles)
{
    g_demos.clear();
    std::ifstream in(list);
    std::string line;
    while (std::getline(in, line) && int(g_demos.size()) < MaxDemos) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const size_t tab = line.find('\t');
        if (line.empty() || line[0] == '#' || tab == std::string::npos)
            continue;
        Demo d{line.substr(0, tab), line.substr(tab + 1)};
        std::error_code ec;
        if (checkFiles && !std::filesystem::exists(list.parent_path() / d.file, ec))
            continue;
        g_demos.push_back(std::move(d));
    }
    std::vector<slint::SharedString> titles;
    for (const Demo& d : g_demos)
        titles.emplace_back(d.title);
    (*TheApp().ui)->global<Commands>().set_demo_songs(std::make_shared<slint::VectorModel<slint::SharedString>>(titles));
    TheApp().dirty = true;
}

void OpenDemo(int i)
{
    if (i < 0 || i >= int(g_demos.size()))
        return;
    const std::filesystem::path path = DemoDir() / g_demos[size_t(i)].file;
#ifdef __EMSCRIPTEN__
    // Fetched the first time (the browser caches it), then opened.
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        emscripten_async_wget(("demos/" + g_demos[size_t(i)].file).c_str(), path.string().c_str(),
            [](const char* file) {
                std::string f = file;
                slint::invoke_from_event_loop([f] { openSongPath(f, false); });
            },
            [](const char* file) { std::fprintf(stderr, "MED: could not fetch the demo song %s\n", file); });
        return;
    }
#endif
    openSongPath(path.string(), false);
}

} // namespace

MED_UI_STARTUP(62)
{
    for (int i = 0; i < MaxDemos; i++)
        commands::Register(DemoCommand + i, {[i] { OpenDemo(i); }});
#ifdef __EMSCRIPTEN__
    std::error_code ec;
    std::filesystem::create_directories(DemoDir(), ec);
    emscripten_async_wget("demos/demos.txt", (DemoDir() / "demos.txt").string().c_str(),
        [](const char* file) {
            std::string f = file;
            slint::invoke_from_event_loop([f] { ReadList(f, false); });
        },
        [](const char*) {});
#else
    ReadList(DemoDir() / "demos.txt", true);
#endif
}

} // namespace mainwin
