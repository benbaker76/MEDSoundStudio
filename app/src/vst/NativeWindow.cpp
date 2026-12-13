// The Win32 user API (SetParent, GetClientRect ...), which the rest of the
// app keeps out with NOUSER (app/CMakeLists.txt), before anything includes
// windows.h.
#if defined(_WIN32)
#undef NOUSER
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "vst/NativeWindow.h"

#include <slint.h>

#include <algorithm>
#include <mutex>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__) || defined(__FreeBSD__)
#if __has_include(<X11/Xlib.h>)
#include <X11/Xlib.h>
#define MED_VST_X11 1
#endif
#endif

namespace vst {

namespace {

// ---------------------------------------------------------------------------
// The editor windows' events, kept from the main window.

std::mutex g_idsLock;
std::vector<std::pair<SDL_WindowID, NativeWindow*>> g_windows;
SDL_EventFilter g_nextFilter = nullptr;
void* g_nextUser = nullptr;
bool g_filterSet = false;

SDL_WindowID EventWindow(const SDL_Event& e)
{
    if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST)
        return e.window.windowID;
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        return e.key.windowID;
    case SDL_EVENT_TEXT_EDITING:
    case SDL_EVENT_TEXT_INPUT:
        return e.text.windowID;
    case SDL_EVENT_MOUSE_MOTION:
        return e.motion.windowID;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return e.button.windowID;
    case SDL_EVENT_MOUSE_WHEEL:
        return e.wheel.windowID;
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT:
    case SDL_EVENT_DROP_COMPLETE:
    case SDL_EVENT_DROP_POSITION:
        return e.drop.windowID;
    default:
        return 0;
    }
}

bool SDLCALL Filter(void* user, SDL_Event* e)
{
    const SDL_WindowID id = EventWindow(*e);
    if (id) {
        std::lock_guard<std::mutex> g(g_idsLock);
        auto it = std::find_if(g_windows.begin(), g_windows.end(), [id](const auto& p) { return p.first == id; });
        if (it != g_windows.end()) {
            if (e->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                // Looked up again on the UI thread: the window may be gone.
                slint::invoke_from_event_loop([id] {
                    NativeWindow* w = nullptr;
                    {
                        std::lock_guard<std::mutex> g2(g_idsLock);
                        for (auto& p : g_windows)
                            if (p.first == id)
                                w = p.second;
                    }
                    if (w && w->onClose)
                        w->onClose();
                });
            }
            return false;
        }
    }
    (void)user;
    return g_nextFilter ? g_nextFilter(g_nextUser, e) : true;
}

// UI thread only. The filter goes in outside the lock: SDL runs the queue
// through it at once.
void Register(SDL_WindowID id, NativeWindow* w)
{
    if (!g_filterSet) {
        SDL_GetEventFilter(&g_nextFilter, &g_nextUser);
        SDL_SetEventFilter(&Filter, nullptr);
        g_filterSet = true;
    }
    std::lock_guard<std::mutex> g(g_idsLock);
    g_windows.emplace_back(id, w);
}

void Unregister(SDL_WindowID id)
{
    std::lock_guard<std::mutex> g(g_idsLock);
    g_windows.erase(std::remove_if(g_windows.begin(), g_windows.end(), [id](const auto& p) { return p.first == id; }),
                    g_windows.end());
}

// One of our host windows, still there.
[[maybe_unused]] bool Registered(void* handle)
{
    std::lock_guard<std::mutex> g(g_idsLock);
    for (auto& p : g_windows)
        if (p.second->Handle() == handle)
            return true;
    return false;
}

#if MED_VST_X11
// Xlib is not linked (SDL loads it itself): the three calls are looked up
// in the library SDL already loaded.
struct Xlib {
    Display* display = nullptr;
    SDL_SharedObject* lib = nullptr;
    Status (*queryTree)(Display*, Window, Window*, Window*, Window**, unsigned int*) = nullptr;
    Status (*getAttributes)(Display*, Window, XWindowAttributes*) = nullptr;
    int (*free)(void*) = nullptr;
    XErrorHandler (*setErrorHandler)(XErrorHandler) = nullptr;
    int (*sync)(Display*, Bool) = nullptr;

    bool Load()
    {
        if (queryTree)
            return true;
        lib = SDL_LoadObject("libX11.so.6");
        if (!lib)
            return false;
        queryTree = reinterpret_cast<decltype(queryTree)>(SDL_LoadFunction(lib, "XQueryTree"));
        getAttributes = reinterpret_cast<decltype(getAttributes)>(SDL_LoadFunction(lib, "XGetWindowAttributes"));
        free = reinterpret_cast<decltype(free)>(SDL_LoadFunction(lib, "XFree"));
        setErrorHandler = reinterpret_cast<decltype(setErrorHandler)>(SDL_LoadFunction(lib, "XSetErrorHandler"));
        sync = reinterpret_cast<decltype(sync)>(SDL_LoadFunction(lib, "XSync"));
        return queryTree && getAttributes && free && setErrorHandler && sync;
    }
} g_x11;

// A window the plug-in destroyed (BadWindow) must not end the program, as
// Xlib's default handler would: errors are counted while a query runs.
int g_xErrors = 0;
int SwallowXError(Display*, XErrorEvent*)
{
    g_xErrors++;
    return 0;
}
struct XErrorTrap {
    XErrorHandler old;
    XErrorTrap() : old(g_x11.setErrorHandler(&SwallowXError)) { g_xErrors = 0; }
    ~XErrorTrap()
    {
        g_x11.sync(g_x11.display, False);
        g_x11.setErrorHandler(old);
    }
    bool Failed() const
    {
        g_x11.sync(g_x11.display, False);
        return g_xErrors != 0;
    }
};
#endif

} // namespace

std::unique_ptr<NativeWindow> NativeWindow::Create(const std::string& title, SDL_Window* parent)
{
    // MED's VSTWidget: Qt::Tool | Qt::WindowStaysOnTopHint.
    SDL_Window* w = SDL_CreateWindow(title.c_str(), 400, 100, SDL_WINDOW_HIDDEN | SDL_WINDOW_UTILITY);
    if (!w)
        return nullptr;
    if (parent)
        SDL_SetWindowParent(w, parent);
    const SDL_PropertiesID props = SDL_GetWindowProperties(w);
    void* handle = nullptr;
#if defined(_WIN32)
    handle = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif MED_VST_X11
    const Sint64 xid = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    if (xid) {
        g_x11.display = static_cast<Display*>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
        if (g_x11.display && g_x11.Load())
            handle = reinterpret_cast<void*>(uintptr_t(xid));
    }
#else
    (void)props;
#endif
    if (!handle) {
        SDL_DestroyWindow(w);
        return nullptr;
    }
    std::unique_ptr<NativeWindow> nw(new NativeWindow);
    nw->window_ = w;
    nw->id_ = SDL_GetWindowID(w);
    nw->handle_ = handle;
    Register(nw->id_, nw.get());
    return nw;
}

NativeWindow::~NativeWindow()
{
    Unregister(id_);
    if (window_)
        SDL_DestroyWindow(window_);
}

void NativeWindow::SetTitle(const std::string& title)
{
    SDL_SetWindowTitle(window_, title.c_str());
}

void NativeWindow::Resize(int w, int h)
{
    SDL_SetWindowSize(window_, std::max(w, 1), std::max(h, 1));
}

void NativeWindow::Show(int x, int y)
{
    if (x != -1000 || y != -1000) {
        SDL_SetWindowPosition(window_, x, y);
    } else if (SDL_Window* parent = SDL_GetWindowParent(window_)) {
        // Qt put a new tool window over its parent's centre
        int px = 0, py = 0, pw = 0, ph = 0, w = 0, h = 0;
        SDL_GetWindowPosition(parent, &px, &py);
        SDL_GetWindowSize(parent, &pw, &ph);
        SDL_GetWindowSize(window_, &w, &h);
        SDL_SetWindowPosition(window_, px + (pw - w) / 2, py + (ph - h) / 2);
    }
    SDL_ShowWindow(window_);
    SDL_RaiseWindow(window_);
}

bool NativeWindow::Visible() const
{
    return (SDL_GetWindowFlags(window_) & SDL_WINDOW_HIDDEN) == 0;
}

bool NativeWindow::Position(int& x, int& y) const
{
    return SDL_GetWindowPosition(window_, &x, &y);
}

void NativeWindow::Raise()
{
    SDL_RaiseWindow(window_);
}

void* ChildWindow(void* host)
{
    if (!host)
        return nullptr;
#if defined(_WIN32)
    if (!Registered(host))
        return nullptr;
    return GetWindow(static_cast<HWND>(host), GW_CHILD);
#elif MED_VST_X11
    if (!g_x11.display || !g_x11.Load() || !Registered(host))
        return nullptr;
    XErrorTrap trap;
    Window root = 0, parent = 0, *children = nullptr;
    unsigned int n = 0;
    void* first = nullptr;
    if (g_x11.queryTree(g_x11.display, Window(reinterpret_cast<uintptr_t>(host)), &root, &parent, &children, &n)) {
        if (n > 0 && children)
            first = reinterpret_cast<void*>(uintptr_t(children[0]));
        if (children)
            g_x11.free(children);
    }
    return trap.Failed() ? nullptr : first;
#else
    return nullptr;
#endif
}

bool NativeSize(void* handle, int& w, int& h)
{
    if (!handle)
        return false;
#if defined(_WIN32)
    RECT r;
    if (!GetWindowRect(static_cast<HWND>(handle), &r))
        return false;
    w = int(r.right - r.left);
    h = int(r.bottom - r.top);
    return true;
#elif MED_VST_X11
    if (!g_x11.display || !g_x11.Load())
        return false;
    XErrorTrap trap;
    XWindowAttributes a{};
    if (!g_x11.getAttributes(g_x11.display, Window(reinterpret_cast<uintptr_t>(handle)), &a) || trap.Failed())
        return false;
    w = a.width;
    h = a.height;
    return true;
#else
    (void)w;
    (void)h;
    return false;
#endif
}

} // namespace vst
