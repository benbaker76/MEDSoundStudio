#include "instr/HighlifeEditWindow.h"

#include "App.h"
#include "Commands.h"
#include "FileDialogs.h"
#include "dialogs/MessageBox.h"
#include "editor/GlWidget.h"
#include "editor/Slots.h"
#include "gfx/Gl.h"
#include "instr/InstrCommands.h"
#include "instr/InstrCommon.h"
#include "ui/HostEvents.h"
#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/HighLife.h>
#include <med/HighLifeGui.h>
#include <med/Host.h>
#include <med/Song.h>

#include <SDL3/SDL.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace instr {

namespace {

using med::HighLifeInstrument;

// g_highlifeEditWindow (0xDC09EC): the window when it is open.
bool g_windowOpen = false;
// g_highlifeEditInstr (0xDC09F0): the instrument whose editor it shows.
int g_editInstr = -1;

// instrument idx's HighLife instance, when it is a HighLife instrument
HighLifeInstrument* HighLifeOf(int idx)
{
    med::Song* s = CurSong();
    if (!s || unsigned(idx) >= 0x3F)
        return nullptr;
    med::Instrument* in = s->instrument(unsigned(idx));
    if (!in || in->type != med::InstrumentType::HighLife)
        return nullptr;
    return in->highLife.get();
}

// the editor's close (vtable +116 -> editor +16) when it is open (CHighLife+396)
void CloseEditorOf(int idx)
{
    if (HighLifeInstrument* hl = HighLifeOf(idx))
        if (hl->isEditorOpen())
            hl->closeEditor();
}

// The editor shown: g_editInstr's, when its editor is open.
HighLifeInstrument* EditorShown()
{
    HighLifeInstrument* hl = g_windowOpen ? HighLifeOf(g_editInstr) : nullptr;
    return hl && hl->isEditorOpen() ? hl : nullptr;
}

// HighLife's calls run under the song lock, as MED's (med/HighLife.h).
std::unique_lock<std::recursive_mutex> SongLock()
{
    return std::unique_lock<std::recursive_mutex>(med::app().songLock);
}

void SetCursor(med::hlgui::Cursor c)
{
    static SDL_Cursor* cursors[6] = {};
    static const SDL_SystemCursor ids[6] = {SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_TEXT,
                                            SDL_SYSTEM_CURSOR_EW_RESIZE, SDL_SYSTEM_CURSOR_NS_RESIZE,
                                            SDL_SYSTEM_CURSOR_NWSE_RESIZE, SDL_SYSTEM_CURSOR_MOVE};
    const int i = int(c);
    if (i < 0 || i >= 6)
        return;
    if (!cursors[i])
        cursors[i] = SDL_CreateSystemCursor(ids[i]);
    if (cursors[i])
        SDL_SetCursor(cursors[i]);
}

// The GL view: HighLife's pixels as a texture, the mouse to HighLife.
class HighLifeView final : public editor::GlWidget {
public:
    ~HighLifeView() override
    {
        if (tex_)
            glDeleteTextures(1, &tex_);
    }

    void Paint(editor::Canvas& c) override
    {
        HighLifeInstrument* hl = EditorShown();
        const uint32_t* px = nullptr;
        if (hl) {
            auto lock = SongLock();
            px = hl->editorPixels();
            if (px && hl->editorVersion() != uploaded_)
                Upload(px, hl->editorVersion());
        }
        if (!px || !tex_) {
            c.Fill(0, 0, Width(), Height(), 0x404048);
            c.Text("Not a highlife instrument.", 16, 16, 0xE0E0E0);
            return;
        }
        c.Image(tex_, 0, 0, float(HighLifeInstrument::EditorPixelWidth), float(HighLifeInstrument::EditorPixelHeight));
    }

    void MouseEvent(const editor::Mouse& m) override
    {
        HighLifeInstrument* hl = EditorShown();
        if (!hl)
            return;
#ifdef __EMSCRIPTEN__
        // a file picker the browser closed without answering
        if (HighLifeInstrument::editorBusy() && m.kind == editor::Mouse::Kind::Down)
            HighLifeInstrument::editorCancelQuestion();
#endif
        using K = editor::Mouse::Kind;
        const int x = int(m.x), y = int(m.y);
        auto lock = SongLock();
        if ((m.kind == K::Down || m.kind == K::DoubleClick) && m.button == editor::Mouse::Button::Left)
            hl->editorMouse(HighLifeInstrument::EditorMouse::Down, x, y);
        else if (m.kind == K::Up && m.button == editor::Mouse::Button::Left)
            hl->editorMouse(HighLifeInstrument::EditorMouse::Up, x, y);
        else if (m.kind == K::Move)
            hl->editorMouse(HighLifeInstrument::EditorMouse::Move, x, y);
        Invalidate();
    }

    // Forget the texture's contents (another instrument's editor).
    void Reset() { uploaded_ = 0; }

private:
    void Upload(const uint32_t* px, uint64_t version)
    {
        constexpr int W = HighLifeInstrument::EditorPixelWidth, H = HighLifeInstrument::EditorPixelHeight;
        rgba_.resize(size_t(W) * H * 4);
        for (size_t i = 0; i < size_t(W) * H; ++i) {
            rgba_[i * 4 + 0] = uint8_t(px[i] >> 16);
            rgba_[i * 4 + 1] = uint8_t(px[i] >> 8);
            rgba_[i * 4 + 2] = uint8_t(px[i]);
            rgba_[i * 4 + 3] = 0xFF;
        }
        if (!tex_) {
            glGenTextures(1, &tex_);
            glBindTexture(GL_TEXTURE_2D, tex_);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba_.data());
        } else {
            glBindTexture(GL_TEXTURE_2D, tex_);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, rgba_.data());
        }
        uploaded_ = version;
    }

    unsigned tex_ = 0;
    uint64_t uploaded_ = 0;
    std::vector<uint8_t> rgba_;
};

HighLifeView& View()
{
    static HighLifeView view;
    return view;
}

const ::HighLifeUi& Ui()
{
    return (*TheApp().ui)->global<::HighLifeUi>();
}

void SetShown(bool shown)
{
    // The GL view goes with the window (Slint may still report its old
    // area while it takes the window down: EditorHost keeps it hidden).
    if (shown)
        TheApp().editors.ShowGroup("highlife");
    else
        TheApp().editors.HideGroup("highlife");
    Ui().set_shown(shown);
    commands::RefreshStates();   // the toolbar's HighLife button
    if (!shown)
        SetCursor(med::hlgui::Cursor::Arrow);
    TheApp().dirty = true;
}

// The editor's file dialog filters ("*.wav;*.mp3") as SDL's ("wav;mp3", "*").
std::vector<files::Filter> Filters(const med::hlgui::FileRequest& r)
{
    std::vector<files::Filter> out;
    for (const auto& [name, patterns] : r.filters) {
        std::string pattern;
        size_t a = 0;
        while (a <= patterns.size()) {
            size_t b = patterns.find(';', a);
            if (b == std::string::npos)
                b = patterns.size();
            std::string p = patterns.substr(a, b - a);
            if (p.rfind("*.", 0) == 0)
                p = p.substr(2);
            if (p == "*" || p.empty()) {
                pattern = "*";
                break;
            }
            pattern += (pattern.empty() ? "" : ";") + p;
            a = b + 1;
        }
        out.push_back({name, pattern});
    }
    return out;
}

void SetHost()
{
    med::hlgui::Host h;
    h.changed = [] { View().Invalidate(); };
    h.setCursor = SetCursor;
    h.keyDown = [](int vk) {
        const SDL_Keymod mod = SDL_GetModState();
        return (vk == 0x10 && (mod & SDL_KMOD_SHIFT)) || (vk == 0x11 && (mod & SDL_KMOD_CTRL)) ||
               (vk == 0x12 && (mod & SDL_KMOD_ALT));
    };
    h.popupMenu = [](const std::vector<med::hlgui::MenuItem>& items, int x, int y, std::function<void(int)> chosen) {
        std::vector<ui::MenuItem> menu;
        menu.reserve(items.size());
        for (const auto& i : items) {
            ui::MenuItem m;
            m.id = i.id;
            m.text = i.text;
            m.separator = i.separator;
            m.checked = i.checked;
            m.columnBreak = i.columnBreak;
            menu.push_back(std::move(m));
        }
        const gfx::Rect& a = View().Area();
        ui::PopupMenu(menu, a.x + float(x), a.y + float(y), [chosen](int id) {
            auto lock = SongLock();
            chosen(id);
            View().Invalidate();
        });
    };
    h.messageBox = [](const std::string& text, const std::string& caption, unsigned type,
                      std::function<void(int)> answered) {
        ui::MessageBox(text, caption, type, [answered](int r) {
            auto lock = SongLock();
            answered(r);
            View().Invalidate();
        });
    };
    h.fileDialog = [](const med::hlgui::FileRequest& r, std::function<void(std::vector<std::string>)> done) {
        auto answer = [done](std::vector<std::string> paths) {
            auto lock = SongLock();
            done(std::move(paths));
            View().Invalidate();
        };
        if (r.save) {
            files::SaveFile(Filters(r), r.defaultName, [answer](std::string path) {
                answer(path.empty() ? std::vector<std::string>{} : std::vector<std::string>{path});
            });
        } else {
            files::OpenFiles(Filters(r), r.multiple, answer);
        }
    };
    med::hlgui::setHost(std::move(h));
}

// The editor's 16 ms timer (WM_TIMER) while the window is open; a frame
// when its pixels changed.
bool Tick()
{
    HighLifeInstrument* hl = EditorShown();
    if (!hl)
        return false;
    static uint64_t last = 0;
    const uint64_t now = SDL_GetTicks();
    auto lock = SongLock();
    if (now - last >= 16) {
        last = now;
        hl->idleEditor();
    }
    static uint64_t seen = 0;
    const uint64_t v = hl->editorVersion();
    if (v != seen) {
        seen = v;
        View().Invalidate();
        return true;
    }
    return false;
}

} // namespace

// 0x44A0E0
void HighlifeEditWindow::ShowForCurrentInstrument(bool show)
{
    med::Song* s = CurSong();
    if (!s)
        return;
    if (g_editInstr != s->curInstrument)
        CloseEditorOf(g_editInstr);
    if (!show && !g_windowOpen)
        return;
    const int cur = s->curInstrument;
    g_editInstr = cur;
    View().Reset();
    if (unsigned(cur) < 0x3F) {
        med::Instrument* in = s->instrument(unsigned(cur));
        if (in && in->type == med::InstrumentType::HighLife && in->highLife) {
            HighLifeInstrument* hl = in->highLife.get();
            auto lock = SongLock();
            if (hl->isEditorOpen())
                hl->closeEditor();
            // MWindow::createWindow("HighLifeEdWClass", title, ...) and the
            // editor's open(hwnd)
            hl->openEditor();
            Ui().set_title(slint::SharedString("HighLife Editor: " + in->name));
            g_windowOpen = true;
            SetShown(true);
            View().Invalidate();
            return;
        }
    }
    // "Not a highlife instrument." in the window's title
    Ui().set_title("Not a highlife instrument.");
    g_windowOpen = true;
    SetShown(true);
    View().Invalidate();
}

// 0x447A10
void HighlifeEditWindow::OnClose()
{
    med::Song* s = CurSong();
    {
        auto lock = SongLock();
        if (s && g_editInstr != s->curInstrument)
            CloseEditorOf(g_editInstr);
        if (s)
            CloseEditorOf(s->curInstrument);
    }
    g_windowOpen = false;
    SetShown(false);
}

bool HighlifeEditWindow::IsOpen()
{
    return g_windowOpen;
}

// cmd_highlifeEditor (0x44A3B0, command 40310)
void CmdHighlifeEditor()
{
    HighlifeEditWindow::ShowForCurrentInstrument(true);
}

MED_UI_STARTUP(60)
{
    SetHost();
    Ui().set_slot(editor::slot::HighLife);
    TheApp().editors.Attach(editor::slot::HighLife, &View(), "highlife");
    Ui().on_close([] { HighlifeEditWindow::OnClose(); });
    TheApp().frameHooks.push_back(Tick);
    commands::Register(40310, {CmdHighlifeEditor, {}, [] { return HighlifeEditWindow::IsOpen(); }});
    // OctaMEDWin's instrument selection called ShowForCurrentInstrument(false)
    // (0x44B53F); every change of the current instrument reaches the
    // instrument list's message 0x8100 here.
    ui::OnInstrMsg(med::InstrWindow::InstrumentList, [](med::InstrMsg msg, uintptr_t, intptr_t) {
        if (msg == med::InstrMsg::Refresh)
            HighlifeEditWindow::ShowForCurrentInstrument(false);
    });
}

} // namespace instr
