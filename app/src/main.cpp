// MED SoundStudio: the program around libmed (docs/PLAN.md). An SDL3
// window with an OpenGL context; Slint draws the menus, toolbar, panels
// and dialogs over the GL views (platform/SdlSlintPlatform); audio through
// SDL3, pulled from MED's mixer.
//
//     MED [song] [--cfg MED.cfg] [--play] [--dialog id] [--command id]... [--msgbox text]
//         [--screenshot file.png [--frames N | --screenshot-ms T]]
//     --command runs a command id once the window is up (menu items, panels:
//     40043 the sample editor ...), for checks by screenshot.
//     MED_PROBE=1: log the player / render / position state twice a second.
#include "App.h"

// WinMain on Windows (the executable is a GUI one), main elsewhere.
#include <SDL3/SDL_main.h>
#include "Commands.h"
#include "MedHost.h"
#include "dialogs/Dialog.h"
#include "dialogs/MessageBox.h"
#include "LangStrings.h"
#include "gfx/Gl.h"
#include "mainwin/OctaMEDApp.h"
#include "mainwin/OctaMEDWin.h"
#include "mainwin/SongFileState.h"
#include "mainwin/StatusMsg.h"
#include "platform/SdlSlintPlatform.h"
#include "ui/Startup.h"
#include "ui/WindowTheme.h"
#include "viz/Analyzer.h"
#include "viz/VizSettings.h"
#include "WindowIcon.h"
#include "platform/Web.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Errors.h>
#include <med/Player.h>
#include <med/Song.h>
#include <med/SongLoader.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

namespace {

App g_app;
MedHost g_host;

bool SaveScreenshot(const std::string& path, int w, int h)
{
    std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!s)
        return false;
    for (int y = 0; y < h; y++)  // GL's rows run bottom up
        std::memcpy(static_cast<uint8_t*>(s->pixels) + static_cast<size_t>(y) * s->pitch,
                    pixels.data() + static_cast<size_t>(h - 1 - y) * w * 4, static_cast<size_t>(w) * 4);
    const bool ok = SDL_SavePNG(s, path.c_str());
    SDL_DestroySurface(s);
    return ok;
}

editor::Key ToKey(const slint::private_api::KeyEvent& e)
{
    editor::Key k;
    k.text = std::string(e.text.data(), e.text.size());
    k.control = e.modifiers.control;
    k.shift = e.modifiers.shift;
    k.alt = e.modifiers.alt;
    k.repeat = e.repeat;
    return k;
}

editor::Mouse ToMouse(const slint::private_api::PointerEvent& e, float x, float y)
{
    using slint::private_api::PointerEventButton;
    using slint::private_api::PointerEventKind;
    editor::Mouse m;
    m.kind = e.kind == PointerEventKind::Down ? editor::Mouse::Kind::Down
           : e.kind == PointerEventKind::Up   ? editor::Mouse::Kind::Up
                                              : editor::Mouse::Kind::Move;
    m.button = e.button == PointerEventButton::Left     ? editor::Mouse::Button::Left
             : e.button == PointerEventButton::Right    ? editor::Mouse::Button::Right
             : e.button == PointerEventButton::Middle   ? editor::Mouse::Button::Middle
                                                        : editor::Mouse::Button::None;
    m.x = x;
    m.y = y;
    m.shift = e.modifiers.shift;
    m.control = e.modifiers.control;
    m.alt = e.modifiers.alt;
    return m;
}

void WireUi()
{
    MainWindow& ui = **g_app.ui;
    const auto& gl = ui.global<GlInput>();
    gl.on_geometry([](int slot, float x, float y, float w, float h) {
        g_app.editors.SetArea(slot, {x, y, w, h});
        g_app.dirty = true;
    });
    gl.on_key_pressed([](int slot, const slint::private_api::KeyEvent& e) {
        const bool used = g_app.editors.KeyPressed(slot, ToKey(e));
        if (used)
            g_app.dirty = true;
        return used;
    });
    gl.on_key_released([](int slot, const slint::private_api::KeyEvent& e) {
        return g_app.editors.KeyReleased(slot, ToKey(e));
    });
    gl.on_pointer([](int slot, const slint::private_api::PointerEvent& e, float x, float y) {
        g_app.editors.Pointer(slot, ToMouse(e, x, y));
    });
    gl.on_moved([](int slot, float x, float y) { g_app.editors.Moved(slot, x, y); });
    gl.on_scroll([](int slot, const slint::private_api::PointerScrollEvent& e, float x, float y) {
        editor::Mouse at;
        at.x = x;
        at.y = y;
        at.shift = e.modifiers.shift;
        at.control = e.modifiers.control;
        at.alt = e.modifiers.alt;
        // Slint's delta is positive when the content should move down (the
        // wheel turned away); GlWidget::Wheel's dy is positive towards the user.
        const bool used = g_app.editors.Scroll(slot, -e.delta_x, -e.delta_y, at);
        if (used)
            g_app.dirty = true;
        return used;
    });
    gl.on_focused([](int slot, bool focus) { g_app.editors.Focused(slot, focus); });

    commands::Init();
    ui::InitDialogs();
    ui::RunStartups();
    mainwin::OctaMEDApp::ConstructMidi();
    mainwin::OctaMEDWin::Create();
}

void HandleSdlEvent(const SDL_Event& event)
{
    if (event.type == SDL_EVENT_QUIT) {
        if (g_app.screenshot.empty())
            mainwin::OctaMEDWin::OnClose();   // WM_CLOSE: File/Exit, which asks about changes
        else
            g_app.running = false;
    } else if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) {
        std::string path = event.drop.data;
        slint::invoke_from_event_loop([path] { mainwin::OctaMEDWin::OnDropFile(path); });
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED || event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        mainwin::OctaMEDWin::OnActivateApp(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);   // WM_ACTIVATEAPP
        g_app.platform->HandleEvent(event);
    } else if (event.type != g_app.platform->WakeEventType())
        g_app.platform->HandleEvent(event);
    if (event.type == SDL_EVENT_WINDOW_RESIZED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
        g_app.dirty = true;
    if (event.type == SDL_EVENT_SYSTEM_THEME_CHANGED && ui::CurrentWindowTheme() == ui::WindowTheme::System)
        ui::ApplyWindowTheme();   // System: follow the desktop
}

void Frame()
{
    SDL_Event event;
    auto* adapter = g_app.platform->Adapter();
    const bool playing = med::app().player && med::app().player->playing;
    const bool busy = g_app.dirty || playing || (adapter && adapter->NeedsRedraw()) || !g_app.screenshot.empty();
    if (!busy && SDL_WaitEventTimeout(&event, 16))
        HandleSdlEvent(event);
    while (SDL_PollEvent(&event))
        HandleSdlEvent(event);
    g_app.platform->RunPendingTasks();
    if (g_app.platform->QuitRequested())
        g_app.running = false;
    if (playing)
        g_app.dirty = true;   // the play position moves (scheduler events)
    // the visualizations: levels for this frame; bars still falling after a
    // stop, or animated text, need frames too
    viz::Update(playing);
    for (const auto& hook : g_app.frameHooks)
        if (hook())
            g_app.dirty = true;
    // scopes: redraw while sounding, and once more when the sound stops so
    // they fall flat (that frame has no other reason to redraw)
    static bool wasSounding = false;
    const bool sounding = viz::Sounding();
    if (viz::Moving() || viz::Current().textEffect != 0 ||
        (viz::Current().scopes && (sounding || wasSounding)))
        g_app.dirty = true;
    wasSounding = sounding;
    static uint64_t lastProbe = 0;
    if (SDL_getenv("MED_PROBE") && SDL_GetTicks() - lastProbe >= 500 && med::app().player) {
        lastProbe = SDL_GetTicks();
        auto* p = med::app().player.get();
        auto* ss = med::app().curSong ? med::app().curSong->curSubSong : nullptr;
        SDL_Log("probe: playing=%d running=%d rendered=%llu devFrames=%llu subsong line=%d player line=%d",
                int(p->playing), int(p->running), (unsigned long long)p->renderedFrames,
                (unsigned long long)g_app.audio.FramesRendered(), ss ? ss->position.line : -1, p->playPos.line);
    }

    adapter = g_app.platform->Adapter();
    if (!adapter)
        return;
    const bool slintChanged = adapter->RenderIfNeeded();
    if (!slintChanged && !g_app.dirty && g_app.screenshot.empty())
        return;
    g_app.dirty = false;

    int fbW = 0, fbH = 0;
    SDL_GetWindowSizeInPixels(g_app.window, &fbW, &fbH);
    const float scale = adapter->ScaleFactor();
    glViewport(0, 0, fbW, fbH);
    const gfx::Color ground = gfx::Color::Rgb(g_app.editors.Ground());
    glClearColor(ground.r, ground.g, ground.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    g_app.text.SetGround(ground);
    g_app.text.SetTime(float(SDL_GetTicks() - g_app.start) / 1000.0f);
    g_app.text.Begin(fbW, fbH);
    g_app.editors.Draw(g_app.text, scale);
    g_app.text.End();
    adapter->Composite(fbW, fbH);

    // --frames counts frames; without vsync (WSLg) they are no measure of
    // time, so --screenshot-ms waits for wall time instead.
    ++g_app.frameCount;
    const bool shotDue = g_app.screenshotMs > 0 ? SDL_GetTicks() - g_app.start >= uint64_t(g_app.screenshotMs)
                                                : g_app.frameCount >= g_app.screenshotFrames;
    if (!g_app.screenshot.empty() && shotDue) {
        SDL_Log(SaveScreenshot(g_app.screenshot, fbW, fbH) ? "saved %s" : "could not save %s", g_app.screenshot.c_str());
        g_app.screenshot.clear();
        g_app.running = false;
    }
    SDL_GL_SwapWindow(g_app.window);
    if (g_app.afterFirstFrame) {
        auto action = std::move(g_app.afterFirstFrame);
        g_app.afterFirstFrame = nullptr;
        action();
    }
}

} // namespace

App& TheApp() { return g_app; }

// 0x4B4280 statusbar_setTextFragment: SB_SETTEXT on the status window.
void SetStatus(const std::string& text)
{
    if (g_app.ui)
        (*g_app.ui)->set_status_text(slint::SharedString(text));
}

void SongChanged()
{
    mainwin::OctaMEDWin::UpdateInstrumentList();
    mainwin::OctaMEDWin::OnUserMessage(med::MainMsg::TitleChanged, 0, 0);
    mainwin::OctaMEDWin::UpdateStatusBar();
    commands::RefreshStates();
    g_app.dirty = true;
}

bool OpenAudio()
{
    int rate = med::Config::getMixRateHz();
    if (rate < 8000)
        rate = 44100;
    return g_app.audio.Open("", rate, 2, -32, [rate](uint8_t* samples, int frames) {
        med::Player* p = med::app().player.get();
        if (p) {
            // MIDI out (and MIDI clock in) line up with what is heard
            p->setOutputLatencyMs(g_app.audio.LatencyMs());
            p->render(reinterpret_cast<float*>(samples), unsigned(frames));
        }
        else
            std::memset(samples, 0, size_t(frames) * 2 * sizeof(float));
        viz::Feed(reinterpret_cast<const float*>(samples), frames, rate);   // the spectrum's input
    });
}

int main(int argc, char** argv)
{
    std::string songArg;
    bool playAtStart = false;
    int dialogAtStart = 0;   // --dialog <resource id>: show one of MED's dialogs (layout checks)
    std::vector<int> commandsAtStart;
    std::string msgboxAtStart;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--screenshot" && i + 1 < argc)
            g_app.screenshot = argv[++i];
        else if (a == "--frames" && i + 1 < argc)
            g_app.screenshotFrames = std::atoi(argv[++i]);
        else if (a == "--screenshot-ms" && i + 1 < argc)
            g_app.screenshotMs = std::atoi(argv[++i]);
        else if (a == "--cfg" && i + 1 < argc)
            g_app.cfgPath = argv[++i];
        else if (a == "--play")
            playAtStart = true;
        else if (a == "--dialog" && i + 1 < argc)
            dialogAtStart = std::atoi(argv[++i]);
        else if (a == "--command" && i + 1 < argc)
            commandsAtStart.push_back(std::atoi(argv[++i]));
        else if (a == "--msgbox" && i + 1 < argc)
            msgboxAtStart = argv[++i];
        else if (!a.empty() && a[0] != '-')
            songArg = a;
    }

    SDL_SetAppMetadata("MED SoundStudio", MED_VERSION, "medsoundstudio");
#ifdef __EMSCRIPTEN__
    web::Init();
    // MED.cfg in the browser's persistent folder (med_pre.js loads it before main)
    if (g_app.cfgPath.empty())
        g_app.cfgPath = std::string(web::DataDir()) + "/MED.cfg";
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
#ifdef __EMSCRIPTEN__
    // WebGL 2
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    g_app.start = SDL_GetTicks();
    g_app.uiThread = std::this_thread::get_id();
    g_app.window = SDL_CreateWindow("MED SoundStudio", 1100, 760,
                                    SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                        SDL_WINDOW_HIDDEN);
    if (!g_app.window) {
        SDL_Log("SDL_CreateWindow: %s", SDL_GetError());
        return 1;
    }
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
    // the title bar's and taskbar's icon (Windows takes the exe's for its
    // shell; X11 and Wayland only know this one). macOS uses the bundle's.
    if (SDL_IOStream* io = SDL_IOFromConstMem(kWindowIconPng, sizeof kWindowIconPng)) {
        if (SDL_Surface* icon = SDL_LoadPNG_IO(io, true)) {
            if (!SDL_SetWindowIcon(g_app.window, icon))
                SDL_Log("window icon: %s", SDL_GetError());
            SDL_DestroySurface(icon);
        }
    }
#endif
    g_app.context = SDL_GL_CreateContext(g_app.window);
    if (!g_app.context) {
        SDL_Log("SDL_GL_CreateContext: %s", SDL_GetError());
        return 1;
    }
    SDL_GL_MakeCurrent(g_app.window, g_app.context);
    SDL_GL_SetSwapInterval(1);
    const char* missing = nullptr;
    if (!gl::Load(&missing)) {
        SDL_Log("OpenGL 3.3 is missing %s", missing ? missing : "?");
        return 1;
    }
    SDL_StartTextInput(g_app.window);

    auto platform = std::make_unique<platform::SdlSlintPlatform>(g_app.window);
    g_app.platform = platform.get();
    slint::platform::set_platform(std::move(platform));
    if (!g_app.text.Init("liberationmono"))
        SDL_Log("MSDF text: no shader or atlas; the tracker will be blank");

    // libmed: the host, MED.cfg, the player (OctaMEDApp's constructor).
    med::setHost(&g_host);
    med::app().mainThreadId = g_app.uiThread;
    med::Config::registerSchema();
    mainwin::OctaMEDApp::Construct();
    if (g_app.cfgPath.empty()) {
        const char* base = SDL_GetBasePath();
        const std::string beside = std::string(base ? base : "") + "MED.cfg";
        if (std::filesystem::exists(beside))
            g_app.cfgPath = beside;
    }
    if (!g_app.cfgPath.empty()) {
        try {
            med::Config::loadFile(g_app.cfgPath);
        } catch (const med::OM_Error& e) {
            SDL_Log("%s: %s", g_app.cfgPath.c_str(), e.message().c_str());
        }
    }
    med::app().player = std::make_unique<med::Player>();

    g_app.ui = MainWindow::create();
    {
        // The key colour: magenta, so the compositor can tell how much of it
        // a translucent grey over a GL view (a shadow) let through.
        const uint32_t key = platform::kKeyColor;
        (*g_app.ui)->global<GlInput>().set_key(slint::Color::from_rgb_uint8(uint8_t((key >> 16) & 0xFF), uint8_t((key >> 8) & 0xFF), uint8_t(key & 0xFF)));
        if (auto* a = g_app.platform->Adapter())
            a->SetKeyColor(key);
    }
    WireUi();

    // app_winMain (0x4BA500): an empty song, the window, "Ready.", then the
    // song named on the command line (0x8112) or the default song (0x8114),
    // and the title (0x8103), sent (not posted) as MED did.
    mainwin::OctaMEDApp::setSong(std::make_unique<med::Song>(false));
    (*g_app.ui)->show();
    mainwin::StatusMsg::SetBase(strings::Get(299));
    if (!songArg.empty()) {
        // MED's 0x8112 left g_songFile empty; the port names the file so
        // File/Save writes it back.
        mainwin::SongFile().setPath(songArg);
        mainwin::SongFile().opened();
        g_app.songPath = songArg;
        mainwin::OctaMEDWin::SendMain(med::MainMsg::LoadSong, 0, reinterpret_cast<intptr_t>(songArg.c_str()));
    } else {
        mainwin::OctaMEDWin::SendMain(med::MainMsg::LoadDefaultSong);
    }
    mainwin::OctaMEDWin::SendMain(med::MainMsg::TitleChanged);
    if (auto* a = g_app.platform->Adapter()) {
        a->SetKeyColor(platform::kKeyColor);
    }
    if (!OpenAudio())
        SetStatus("No audio device");
    mainwin::OctaMEDApp::openInputForClock(true);   // following MIDI clock
    if (playAtStart)
        g_app.afterFirstFrame = [] { commands::Run(40089); };
    for (int id : commandsAtStart)
        commands::Run(id);
    if (dialogAtStart)
        ui::Dialog::Show(std::make_unique<ui::Dialog>(dialogAtStart));
    if (!msgboxAtStart.empty())
        ui::MessageBox(msgboxAtStart, "MED SoundStudio", ui::MB_YESNOCANCEL | ui::MB_ICONQUESTION);

#ifdef __EMSCRIPTEN__
    // The page's Open button and dropped files (copied into /med/Songs), and
    // its "Download song". main returns into the browser's frame loop.
    web::SetHooks({
        [](const std::string& path) {
            slint::invoke_from_event_loop([path] { mainwin::OctaMEDWin::OnDropFile(path); });
        },
        [] { slint::invoke_from_event_loop([] { mainwin::downloadSong(); }); },
        nullptr,
    });
    emscripten_set_main_loop([] { Frame(); }, 0, true);
#else
    while (g_app.running)
        Frame();
#endif

    g_app.audio.Close();
    ui::CloseAllDialogs();
    mainwin::OctaMEDApp::Destroy();   // OctaMEDWin::onDestroy 0x4B4240 / ~OctaMEDApp
    med::shutdown();
    (*g_app.ui)->hide();
    g_app.ui.reset();
    g_app.text.Release();
    SDL_GL_DestroyContext(g_app.context);
    SDL_DestroyWindow(g_app.window);
    SDL_Quit();
    return 0;
}
