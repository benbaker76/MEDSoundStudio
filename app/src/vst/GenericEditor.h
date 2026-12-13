// The generic editor of a plug-in without its own (VSTPluginProxy::
// buildGenericEditor 0x4CC1D0, its widgets): in a scroll area, one row per
// parameter, 20 px apart from y = 5: the name (effGetParamName) at
// x 15..134, a green BallSlider at 150..299, the value text
// (effGetParamDisplay, from controlHandler) at 305..354. A GL view in the
// editor window's host area.
#pragma once

#include "editor/GlWidget.h"
#include "vst/BallSlider.h"

#include <memory>
#include <string>
#include <vector>

namespace med {
class VSTPluginProxy;
}

namespace vst {

class GenericEditor : public editor::GlWidget {
public:
    explicit GenericEditor(med::VSTPluginProxy& proxy);

    // The inner widget's size (405 x rows * 20 + 10) and the host area MED
    // gave it: the container at most 750 px high, the preset bar included.
    static constexpr float ContentWidth = 405.0f;
    float ContentHeight() const;
    float HostHeight() const;

    // VSTPluginProxy's updateControls(): every slider re-reads its value.
    void UpdateControls();

    void Paint(editor::Canvas& c) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool Wheel(float dx, float dy, const editor::Mouse& at) override;
    void Resized(float w, float h) override;

private:
    struct Row {
        std::string name;      // QLabel (15, y, 120 x 15)
        std::string display;   // QLabel (305, y, 50 x 15), set by controlHandler
        std::unique_ptr<BallSlider> slider;
    };
    void Layout();
    editor::Mouse ToContent(const editor::Mouse& m) const;
    int SliderAt(float x, float y) const;

    med::VSTPluginProxy& proxy_;
    std::vector<Row> rows_;
    float scroll_ = 0;
    int captured_ = -1;   // the slider that got the press (Qt's mouse grab)
    bool leftHeld_ = false;
};

} // namespace vst
