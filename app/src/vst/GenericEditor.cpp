#include "vst/GenericEditor.h"

#include <med/VSTPluginProxy.h>

#include <algorithm>
#include <cmath>

namespace vst {

namespace {
// The GL views' palette (TrackerTheme's ground and text).
constexpr uint32_t Ground = 0x101114;
constexpr uint32_t NameText = 0x9AA0AC;
constexpr uint32_t ValueText = 0xE5E9F0;
constexpr uint32_t Green = 0x00FF00;   // QColor(0, 255, 0)
constexpr float Em = 11.0f;
constexpr float RowStep = 20.0f, Top = 5.0f;

// QLabel clips its text at its width.
std::string Fit(const editor::Canvas& c, const std::string& s, float width)
{
    const float cw = c.CellWidth(Em);
    const size_t n = cw > 0 ? size_t(std::max(0.0f, std::floor(width / cw))) : s.size();
    return s.size() > n ? s.substr(0, n) : s;
}
} // namespace

// 0x4CC1D0 (the widgets): rows from effGetParamName; each slider caches
// its value while dragged (+53 = 1) and talks to controlHandler, which
// also sets the row's value text.
GenericEditor::GenericEditor(med::VSTPluginProxy& proxy) : proxy_(proxy)
{
    BallSlider::ground = Ground;
    const int32_t n = proxy_.numParameters();
    rows_.resize(size_t(std::max(0, n)));
    for (int32_t i = 0; i < n; i++) {
        Row& r = rows_[size_t(i)];
        r.name = proxy_.parameterName(i);
        r.slider = std::make_unique<BallSlider>(
            [this, i](float& value, bool set) { rows_[size_t(i)].display = proxy_.controlHandler(i, value, set); },
            Green);
        r.slider->cachedWhileDragging = true;
        r.slider->update = [this] { Invalidate(); };
    }
    Layout();
}

float GenericEditor::ContentHeight() const
{
    return Top + RowStep * float(rows_.size()) + 5.0f;
}

float GenericEditor::HostHeight() const
{
    // resize(min(inner + 48, 750)) of the container, less the 32-px preset bar
    return std::min(ContentHeight() + 48.0f, 750.0f) - 32.0f;
}

void GenericEditor::Layout()
{
    for (size_t i = 0; i < rows_.size(); i++)
        rows_[i].slider->SetGeometry(150.0f, Top + RowStep * float(i), 150.0f, 15.0f);
}

void GenericEditor::UpdateControls()
{
    for (Row& r : rows_)
        r.slider->CheckUpdate();
}

void GenericEditor::Resized(float, float h)
{
    scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, ContentHeight() - h));
}

void GenericEditor::Paint(editor::Canvas& c)
{
    c.Fill(0, 0, c.Width(), c.Height(), Ground);
    if (rows_.empty())
        return;
    const float textDy = std::max(0.0f, (15.0f - c.CellHeight(Em)) / 2);
    for (size_t i = 0; i < rows_.size(); i++) {
        Row& r = rows_[i];
        const float y = Top + RowStep * float(i) - scroll_;
        if (y + RowStep < 0 || y > c.Height())
            continue;
        // the slider first: painting it asks controlHandler, which sets the
        // text. It lives in the scrolled content's coordinates; it is drawn
        // where the scroll puts it.
        r.slider->SetGeometry(150.0f, y, 150.0f, 15.0f);
        r.slider->PaintEvent(c);
        r.slider->SetGeometry(150.0f, Top + RowStep * float(i), 150.0f, 15.0f);
        c.Text(Fit(c, r.name, 120.0f), 15.0f, y + textDy, NameText, Em);
        c.Text(Fit(c, r.display, 50.0f), 305.0f, y + textDy, ValueText, Em);
    }
    // QScrollArea's bar, when the rows do not fit
    const float content = ContentHeight();
    if (content > c.Height() + 0.5f) {
        const float track = c.Height();
        const float thumb = std::max(16.0f, track * track / content);
        const float pos = (track - thumb) * scroll_ / (content - track);
        c.Fill(c.Width() - 6, 0, 6, track, 0x1E2128);
        c.Fill(c.Width() - 5, pos, 4, thumb, 0x4C5260);
    }
}

editor::Mouse GenericEditor::ToContent(const editor::Mouse& m) const
{
    editor::Mouse c = m;
    c.y += scroll_;
    return c;
}

int GenericEditor::SliderAt(float x, float y) const
{
    for (size_t i = 0; i < rows_.size(); i++)
        if (rows_[i].slider->Contains(x, y))
            return int(i);
    return -1;
}

void GenericEditor::MouseEvent(const editor::Mouse& m)
{
    const editor::Mouse c = ToContent(m);
    using K = editor::Mouse::Kind;
    using B = editor::Mouse::Button;
    switch (m.kind) {
    case K::Down: {
        if (m.button == B::Left)
            leftHeld_ = true;
        if (captured_ < 0)
            captured_ = SliderAt(c.x, c.y);
        if (captured_ >= 0)
            rows_[size_t(captured_)].slider->MousePressEvent(c);
        break;
    }
    case K::Move:
        if (captured_ >= 0)
            rows_[size_t(captured_)].slider->MouseMoveEvent(c, leftHeld_);
        break;
    case K::Up:
        if (m.button == B::Left)
            leftHeld_ = false;
        if (captured_ >= 0) {
            rows_[size_t(captured_)].slider->MouseReleaseEvent(c);
            captured_ = -1;
        }
        break;
    case K::DoubleClick: {
        const int i = SliderAt(c.x, c.y);
        if (i >= 0)
            rows_[size_t(i)].slider->MouseDoubleClickEvent();
        break;
    }
    }
}

bool GenericEditor::Wheel(float, float dy, const editor::Mouse&)
{
    const float max = std::max(0.0f, ContentHeight() - Height());
    if (max <= 0)
        return false;
    scroll_ = std::clamp(scroll_ + (dy > 0 ? RowStep : dy < 0 ? -RowStep : 0.0f) * 3, 0.0f, max);
    Invalidate();
    return true;
}

} // namespace vst
