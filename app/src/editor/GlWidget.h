// A window MED drew itself with GDI (WM_PAINT, its own window classes),
// drawn here with OpenGL into a GlArea of the Slint layout (glarea.slint).
//
// A port keeps MED's window procedure in shape: WM_PAINT is Paint(Canvas&),
// WM_KEYDOWN / WM_CHAR are KeyDown, WM_xBUTTONDOWN / UP / WM_MOUSEMOVE are
// Mouse, WM_MOUSEWHEEL is Wheel, WM_SETFOCUS / KILLFOCUS are Focus, WM_SIZE
// is Resized, InvalidateRect is Invalidate. Coordinates are the area's
// logical pixels (Slint's), from its top left, as GDI's client coordinates.
//
// Widgets are attached to a slot (editor/Slots.h) with EditorHost::Attach;
// the slot's GlArea gives them their place. Drawing happens on the UI thread
// only; a widget is drawn whenever the frame is (Invalidate asks for one).
#pragma once

#include "gfx/MsdfText.h"

#include <cstdint>
#include <string>

namespace editor {

// Slint's key event: special keys come as private-use characters (Keys
// below), letters as their text.
struct Key {
    std::string text;
    bool control = false, shift = false, alt = false, repeat = false;
};

namespace keys {
// Slint's key codes (slint::platform::key_codes) as UTF-8.
inline constexpr const char* Backspace = "\x08";
inline constexpr const char* Tab = "\x09";
inline constexpr const char* Return = "\x0A";
inline constexpr const char* Escape = "\x1B";
inline constexpr const char* Delete = "\x7F";
inline constexpr const char* Up = "\xEF\x9C\x80";        // U+F700
inline constexpr const char* Down = "\xEF\x9C\x81";      // U+F701
inline constexpr const char* Left = "\xEF\x9C\x82";      // U+F702
inline constexpr const char* Right = "\xEF\x9C\x83";     // U+F703
inline constexpr const char* F1 = "\xEF\x9C\x84";        // U+F704 .. F12 U+F70F
inline constexpr const char* Insert = "\xEF\x9C\xA7";    // U+F727
inline constexpr const char* Home = "\xEF\x9C\xA9";      // U+F729
inline constexpr const char* End = "\xEF\x9C\xAB";       // U+F72B
inline constexpr const char* PageUp = "\xEF\x9C\xAC";    // U+F72C
inline constexpr const char* PageDown = "\xEF\x9C\xAD";  // U+F72D
// F1..F12 by number.
std::string Function(int n);
// The Win32 virtual-key code of a key (VK_UP, 'A', VK_F1 ...), 0 if none:
// for ports of MED's WM_KEYDOWN switches.
int VirtualKey(const Key& k);
// The PC (set 1) scan code of the key on a US layout (WM_KEYDOWN's lParam
// bits 16..23, what MED's keyToNote indexes), 0 if none.
int ScanCode(const Key& k);
} // namespace keys

struct Mouse {
    enum class Kind { Down, Up, Move, DoubleClick } kind = Kind::Move;
    enum class Button { None, Left, Right, Middle } button = Button::None;
    float x = 0, y = 0;   // logical px from the area's top left
    bool shift = false, control = false, alt = false;
};

// What a widget draws with: rectangles, lines and monospaced text, in the
// area's logical pixels, clipped to the area.
class Canvas {
public:
    Canvas(gfx::MsdfText& text, const gfx::Rect& areaLogical, float scale);

    float Width() const { return area_.w; }
    float Height() const { return area_.h; }
    float Scale() const { return scale_; }

    void Fill(float x, float y, float w, float h, uint32_t rgb);
    void Fill(const gfx::Rect& r, uint32_t rgb) { Fill(r.x, r.y, r.w, r.h, rgb); }
    // Translucent: alpha 0..1 over what is drawn already.
    void Fill(float x, float y, float w, float h, uint32_t rgb, float alpha);
    // A rectangle's outline, `width` px wide, inside the rectangle (GDI's
    // Rectangle / FrameRect).
    void Frame(float x, float y, float w, float h, uint32_t rgb, float width = 1);
    // GDI's MoveTo / LineTo: a line `width` px wide.
    void Line(float x0, float y0, float x1, float y1, uint32_t rgb, float width = 1);
    // A polyline through n points (xy pairs).
    void Polyline(const float* xy, int n, uint32_t rgb, float width = 1);
    // A texture (GL_RGBA, the caller's) drawn into x, y, w, h (logical px):
    // what a window drew into a pixel buffer of its own.
    void Image(unsigned texture, float x, float y, float w, float h, float alpha = 1);

    // Monospaced text: `em` px to the em (0: the UI's tracker size, see
    // SetTextSize), its cell top left at x, y. CellWidth / CellHeight are
    // one character's box at that size.
    void Text(const std::string& s, float x, float y, uint32_t rgb, float em = 0);
    float CellWidth(float em = 0) const;
    float CellHeight(float em = 0) const;
    // The default em for Text (MED.cfg's font for the views).
    static void SetTextSize(float em);
    static float TextSize();

    // Draws what is batched so far (before changing the clip).
    void Flush();
    // Narrows the clip to a part of the area (logical px), until PopClip.
    void PushClip(float x, float y, float w, float h);
    void PopClip();

    gfx::MsdfText& Raw() { return text_; }
    // The area in framebuffer pixels, for drawing on Raw() directly.
    gfx::Rect PixelArea() const { return {area_.x * scale_, area_.y * scale_, area_.w * scale_, area_.h * scale_}; }

private:
    void applyClip();
    gfx::MsdfText& text_;
    gfx::Rect area_;   // logical
    float scale_;
    gfx::Rect clip_[8];
    int depth_ = 0;
};

class GlWidget {
public:
    virtual ~GlWidget();

    // WM_PAINT: draw the whole area.
    virtual void Paint(Canvas& c) = 0;
    // WM_KEYDOWN (and WM_CHAR, in k.text): true when used.
    virtual bool KeyDown(const Key& k) { (void)k; return false; }
    virtual bool KeyUp(const Key& k) { (void)k; return false; }
    virtual void MouseEvent(const Mouse& m) { (void)m; }
    // WM_MOUSEWHEEL: dy > 0 is the wheel turned towards the user (down).
    virtual bool Wheel(float dx, float dy, const Mouse& at) { (void)dx; (void)dy; (void)at; return false; }
    virtual void Focus(bool gained) { (void)gained; }
    // WM_SIZE (logical px).
    virtual void Resized(float w, float h) { (void)w; (void)h; }

    // InvalidateRect: the frame is drawn again.
    void Invalidate();
    float Width() const { return area_.w; }
    float Height() const { return area_.h; }
    bool Shown() const { return area_.w > 0 && area_.h > 0; }
    bool HasFocus() const { return focus_; }
    // The area in window coordinates (logical px), for popups beside it.
    const gfx::Rect& Area() const { return area_; }
    int Slot() const { return slot_; }

private:
    friend class EditorHost;
    gfx::Rect area_{};
    int slot_ = 0;
    bool focus_ = false;
};

} // namespace editor
