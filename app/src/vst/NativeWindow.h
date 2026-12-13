// The native window a plug-in's own editor opens into (effEditOpen takes
// an HWND on Windows, an X11 Window id on Linux). MED gave it a QWidget's
// HWND inside its VSTWidget; here it is a window of its own made with SDL
// (a utility window over the main one), since the main window is one GL
// surface. Where SDL gives no such handle (Wayland, macOS for now) there is
// none and the plug-in shows the generic parameter editor.
//
// Events SDL reports for these windows are kept from the main window's
// Slint (an SDL event filter): the plug-in's child window gets its own
// input from the system; closing the window is reported through onClose.
#pragma once

#include <SDL3/SDL.h>

#include <functional>
#include <memory>
#include <string>

namespace vst {

class NativeWindow {
public:
    // Hidden until Show. nullptr when SDL cannot make a window with a
    // handle a plug-in can use.
    static std::unique_ptr<NativeWindow> Create(const std::string& title, SDL_Window* parent);
    ~NativeWindow();
    NativeWindow(const NativeWindow&) = delete;
    NativeWindow& operator=(const NativeWindow&) = delete;

    // What effEditOpen gets.
    void* Handle() const { return handle_; }
    SDL_Window* Window() const { return window_; }

    void SetTitle(const std::string& title);
    void Resize(int w, int h);
    // x, y on the screen; -1000, -1000: where the system puts it.
    void Show(int x, int y);
    bool Visible() const;
    bool Position(int& x, int& y) const;
    void Raise();

    // The close box (on the UI thread).
    std::function<void()> onClose;

private:
    NativeWindow() = default;
    SDL_Window* window_ = nullptr;
    SDL_WindowID id_ = 0;
    void* handle_ = nullptr;
};

// GetWindow(host, GW_CHILD) / XQueryTree's first child: the window the
// plug-in made inside the host; nullptr if none.
void* ChildWindow(void* host);
// GetWindowRect / XGetWindowAttributes of a native window.
bool NativeSize(void* handle, int& w, int& h);

} // namespace vst
