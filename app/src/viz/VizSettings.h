// Settings > Visualizations (a port addition, Vortex Tracker 3's Options >
// Visualizations): the bars drawn behind the tracker while anything sounds
// (a spectrum of the output, each track's VU meter) and the tracker text's
// effects (MSDF glow, rainbow, breathing). Kept in the program's
// preferences folder (visualizations.ini), not MED.cfg.
#pragma once

namespace viz {

struct Settings {
    bool spectrum = true;       // the spectrum analyser
    bool vu = true;             // the tracks' VU meters
    bool scopes = true;         // an oscilloscope in each track's header
    int opacity = 50;           // the bars' (spectrum and VU), % (VT3: the original's half transparent)
    int height = 0;             // 0 half way to the cursor line (VT3's original), 1 up to it
    int colours = 0;            // 0 rainbow, 1 the tracker's note colour
    int textEffect = 0;         // 0 none, 1 rainbow, 2 breathing glow
    int textGlow = 0;           // %
    int textGlowWidth = 35;     // %
    bool textGlowStroke = false;
    int rainbowSpeed = 8;
};

Settings& Current();
void Save();

} // namespace viz
