// The GL views in the holes of the Slint layout (ui/main.slint GlView): the
// tracker, the sample editor's waveform, the synth editor's wave and tables,
// the MIDI message editor's hex view. Each is drawn with MSDF text and
// rectangles under the Slint layer; input arrives as Slint events.
#pragma once

#include "editor/TrackerView.h"
#include "gfx/MsdfText.h"

#include <array>
#include <cstdint>

namespace editor {

enum class View { Tracker = 0, SampleWave, SynthWave, SynthTables, MidiHex, Count };

struct Key {
    std::string text;   // Slint's KeyEvent text (special keys as private-use characters)
    bool control = false, shift = false, alt = false, repeat = false;
};

class EditorHost {
public:
    // Where a view is, in logical pixels (Slint's); empty: not shown.
    void SetArea(View v, const gfx::Rect& logical);
    const gfx::Rect& Area(View v) const { return areas_[size_t(v)]; }

    // Draws every shown view (framebuffer pixels = logical * scale).
    void Draw(gfx::MsdfText& text, float scale);
    // The ground colour of the views; the key colour is one step from it.
    uint32_t Ground() const { return tracker_.Theme().ground; }

    bool KeyPressed(View v, const Key& k);
    bool KeyReleased(View v, const Key& k);
    void Focused(View v) { focus_ = v; }

    TrackerView& Tracker() { return tracker_; }

private:
    std::array<gfx::Rect, size_t(View::Count)> areas_{};
    View focus_ = View::Tracker;
    TrackerView tracker_;
};

} // namespace editor
