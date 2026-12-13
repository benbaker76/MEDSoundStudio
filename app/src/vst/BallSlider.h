// BallSlider (0x4C6000..0x4CB430): the slider of MED's generic VST editor,
// a Qt widget drawing a glossy ball on a track. Here it is a part of a GL
// view (GenericEditor), which places it, passes it the mouse in its own
// coordinates and paints it on its Canvas.
//
// Its value goes through `control` (MED's control(QObject*, float&, bool)
// signal, connected to VSTPluginProxy::controlHandler): set = false reads
// the parameter, set = true writes it.
#pragma once

#include "editor/GlWidget.h"

#include <cstdint>
#include <functional>

namespace vst {

class BallSlider {
public:
    using Control = std::function<void(float& value, bool set)>;

    // 0x4C6000: value and default -1, colour, no drag. MED connected
    // control() to the parent's controlHandler and the parent's
    // updateControls() to checkUpdate().
    BallSlider(Control control, uint32_t rgb);
    // 0x4C62C0 / 0x4C6390 / 0x4C6450 (Qt's destructors): nothing to free.
    ~BallSlider() = default;

    // QWidget::setGeometry (in the parent view's coordinates).
    void SetGeometry(float x, float y, float w, float h);
    bool Contains(float x, float y) const;

    // Mouse in the parent's coordinates; `leftHeld` is QMouseEvent::buttons() & Left.
    void MousePressEvent(const editor::Mouse& m);                       // 0x4C8560
    void MouseMoveEvent(const editor::Mouse& m, bool leftHeld);         // 0x4C82B0
    void MouseReleaseEvent(const editor::Mouse& m);                     // 0x4C6330
    void MouseDoubleClickEvent();                                       // 0x4C6300
    // 0x4C6350 (slot of the parent's updateControls()).
    void CheckUpdate();
    // 0x4CB430
    void PaintEvent(editor::Canvas& c);
    // 0x4CAF60: the ball (an ellipse with MED's gradients).
    static void DrawGlossyBar(editor::Canvas& c, double x, double y, double w, double h, uint32_t rgb,
                              unsigned flags);

    bool cachedWhileDragging = false;   // +53 (set by buildGenericEditor)
    float defaultValue = -1.0f;         // +24 (reset value; never set by MED's generic editor)
    // What the ball is drawn over (Qt blended onto the widget; here the
    // view's ground colour).
    inline static uint32_t ground = 0x101114;

    // QWidget::update / repaint.
    std::function<void()> update;

private:
    void Emit(float& value, bool set) { if (control_) control_(value, set); }
    // QWidget::rect() width / height (QRect's x2 - x1 + 1).
    int W() const { return w_; }
    int H() const { return h_; }

    Control control_;
    float x_ = 0, y_ = 0;
    int w_ = 0, h_ = 0;
    float value_ = -1.0f;         // +20 the value last painted (cached while dragging)
    uint32_t color_;              // +28 QColor
    int lastX_ = -1, lastY_ = -1; // +44, +48 the press / last move position (widget coordinates)
    bool dragging_ = false;       // +52
};

} // namespace vst
