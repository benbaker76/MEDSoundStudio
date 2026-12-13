#include "dialogs/MessageBox.h"

#include "App.h"
#include "LangStrings.h"

#include <deque>
#include <thread>

namespace ui {

namespace {

struct Pending {
    std::string text, caption;
    unsigned flags;
    std::function<void(int)> done;
};
std::deque<Pending> g_queue;   // front: the one shown
bool g_bound = false;

void ShowFront();

void Answer(int result)
{
    if (g_queue.empty())
        return;
    Pending p = std::move(g_queue.front());
    g_queue.pop_front();
    (*TheApp().ui)->global<MsgBox>().set_shown(false);
    TheApp().dirty = true;
    if (p.done)
        p.done(result);
    if (!g_queue.empty())
        ShowFront();
}

void ShowFront()
{
    const Pending& p = g_queue.front();
    const auto& g = (*TheApp().ui)->global<MsgBox>();
    if (!g_bound) {
        g.on_clicked([](int r) { Answer(r); });
        g_bound = true;
    }
    auto b = [](const char* text, int result) { return MsgBoxButton{slint::SharedString(text), result}; };
    std::vector<MsgBoxButton> buttons;
    int escape = 2;
    switch (p.flags & 0xF) {
    case 0x1: buttons = {b("OK", 1), b("Cancel", 2)}; break;
    case 0x2: buttons = {b("Abort", 3), b("Retry", 4), b("Ignore", 5)}; escape = 3; break;
    case 0x3: buttons = {b("Yes", 6), b("No", 7), b("Cancel", 2)}; break;
    case 0x4: buttons = {b("Yes", 6), b("No", 7)}; escape = 7; break;
    case 0x5: buttons = {b("Retry", 4), b("Cancel", 2)}; break;
    default: buttons = {b("OK", 1)}; escape = 1; break;
    }
    int def = (p.flags & 0xF00) == MB_DEFBUTTON3 ? 2 : (p.flags & 0xF00) == MB_DEFBUTTON2 ? 1 : 0;
    if (def >= int(buttons.size()))
        def = 0;
    int icon = 0;
    switch (p.flags & 0xF0) {
    case 0x10: icon = 1; break;
    case 0x20: icon = 2; break;
    case 0x30: icon = 3; break;
    case 0x40: icon = 4; break;
    default: break;
    }
    g.set_caption(slint::SharedString(p.caption.empty() ? std::string("MED SoundStudio") : p.caption));
    g.set_text(slint::SharedString(p.text));
    g.set_icon(icon);
    g.set_buttons(std::make_shared<slint::VectorModel<MsgBoxButton>>(buttons));
    g.set_default_button(def);
    g.set_escape_result(escape);
    g.set_shown(true);
    TheApp().dirty = true;
}

} // namespace

void MessageBox(const std::string& text, const std::string& caption, unsigned flags, std::function<void(int)> done)
{
    auto show = [=, done = std::move(done)]() mutable {
        g_queue.push_back({text, caption, flags, std::move(done)});
        if (g_queue.size() == 1 && TheApp().ui)
            ShowFront();
    };
    if (std::this_thread::get_id() == TheApp().uiThread)
        show();
    else
        slint::invoke_from_event_loop(std::move(show));
}

bool MessageBoxShown()
{
    return !g_queue.empty();
}

} // namespace ui
