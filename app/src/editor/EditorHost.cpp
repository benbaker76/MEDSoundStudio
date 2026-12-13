#include "editor/EditorHost.h"

#include <med/AppState.h>
#include <med/Player.h>

namespace editor {

namespace {

// Slint's key text for the arrow keys (private-use characters).
constexpr const char* kUp = "\xEF\x9C\x80";      // U+F700
constexpr const char* kDown = "\xEF\x9C\x81";    // U+F701
constexpr const char* kLeft = "\xEF\x9C\x82";    // U+F702
constexpr const char* kRight = "\xEF\x9C\x83";   // U+F703
constexpr const char* kPageUp = "\xEF\x9C\xAC";  // U+F72C
constexpr const char* kPageDown = "\xEF\x9C\xAD";// U+F72D

} // namespace

void EditorHost::SetArea(View v, const gfx::Rect& logical)
{
    areas_[size_t(v)] = logical;
}

void EditorHost::Draw(gfx::MsdfText& text, float scale)
{
    auto px = [scale](const gfx::Rect& r) { return gfx::Rect{r.x * scale, r.y * scale, r.w * scale, r.h * scale}; };
    const gfx::Rect& t = areas_[size_t(View::Tracker)];
    if (t.w > 0 && t.h > 0)
        tracker_.Draw(text, px(t), scale);
    // The other views' ports draw here.
    for (View v : {View::SampleWave, View::SynthWave, View::SynthTables, View::MidiHex}) {
        const gfx::Rect& r = areas_[size_t(v)];
        if (r.w > 0 && r.h > 0)
            text.FillRect(px(r), gfx::Color::Rgb(tracker_.Theme().ground));
    }
}

bool EditorHost::KeyPressed(View v, const Key& k)
{
    if (v != View::Tracker)
        return false;
    // The first keys of TrackerWin's handler; the rest come with its port.
    if (k.text == kUp) { tracker_.MoveLines(-1); return true; }
    if (k.text == kDown) { tracker_.MoveLines(1); return true; }
    if (k.text == kPageUp) { tracker_.MoveLines(-16); return true; }
    if (k.text == kPageDown) { tracker_.MoveLines(16); return true; }
    if (k.text == kLeft) { tracker_.MoveTrack(-1); return true; }
    if (k.text == kRight) { tracker_.MoveTrack(1); return true; }
    return false;
}

bool EditorHost::KeyReleased(View, const Key&)
{
    return false;
}

} // namespace editor
