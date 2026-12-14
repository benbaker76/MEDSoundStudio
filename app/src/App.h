// The program's state: the SDL window and GL context, the Slint main window,
// the GL editors, the audio device, and what libmed's host calls need.
// libmed's own state is med::app() (g_app's engine half); this is the UI
// half of MED's OctaMEDApp / OctaMEDWin.
#pragma once

#include "audio/AudioDevice.h"
#include "editor/EditorHost.h"
#include "gfx/MsdfText.h"
#include "main.h"   // generated from ui/main.slint

#include <SDL3/SDL.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace platform {
class SdlSlintPlatform;
}

struct App {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    platform::SdlSlintPlatform* platform = nullptr;
    std::optional<slint::ComponentHandle<MainWindow>> ui;
    gfx::MsdfText text;
    editor::EditorHost editors;
    audio::AudioDevice audio;

    std::thread::id uiThread;
    uint64_t start = 0;
    bool running = true;
    bool dirty = true;   // the GL views need drawing

    std::string songPath;   // MED's g_songFile (SongFileState, 0xDC5608)
    std::string cfgPath;    // MED.cfg

    // --screenshot <file> [--frames N]: draw N frames, save, quit.
    std::string screenshot;
    int screenshotFrames = 30;
    int screenshotMs = 0;   // --screenshot-ms: after this long instead
    int frameCount = 0;
    std::function<void()> afterFirstFrame;

    // Run at the start of every frame, on the UI thread (before the GL
    // views are drawn); one returning true wants the next frame soon, as a
    // window with a timer does (the HighLife editor's 16 ms WM_TIMER).
    std::vector<std::function<bool()>> frameHooks;
};

App& TheApp();
void SetStatus(const std::string& text);
// The song was replaced or changed: title, instrument list, views.
void SongChanged();
// Opens / closes the audio device for the mixing rate MED.cfg asks for.
bool OpenAudio();
