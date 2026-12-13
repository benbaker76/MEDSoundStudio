#include "viz/VizSettings.h"

#include "platform/Web.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace viz {

namespace {

std::string File()
{
#ifdef __EMSCRIPTEN__
    return std::string(web::DataDir()) + "/visualizations.ini";
#else
    char* dir = SDL_GetPrefPath("RBF Software", "MED SoundStudio");
    std::string path = std::string(dir ? dir : "") + "visualizations.ini";
    SDL_free(dir);
    return path;
#endif
}

Settings Load()
{
    Settings s;
    std::ifstream in(File());
    std::map<std::string, int> kv;
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        try {
            kv[line.substr(0, eq)] = std::stoi(line.substr(eq + 1));
        } catch (...) {
        }
    }
    auto get = [&](const char* k, int def, int lo, int hi) {
        auto it = kv.find(k);
        return it == kv.end() ? def : std::clamp(it->second, lo, hi);
    };
    s.spectrum = get("Spectrum", s.spectrum, 0, 1);
    s.vu = get("VU", s.vu, 0, 1);
    s.scopes = get("Scopes", s.scopes, 0, 1);
    s.opacity = get("SpectrumOpacity", s.opacity, 10, 100);
    s.height = get("Height", s.height, 0, 1);
    s.colours = get("Colours", s.colours, 0, 1);
    s.textEffect = get("TextEffect", s.textEffect, 0, 2);
    s.textGlow = get("TextGlow", s.textGlow, 0, 100);
    s.textGlowWidth = get("TextGlowWidth", s.textGlowWidth, 10, 50);
    s.textGlowStroke = get("TextGlowStroke", s.textGlowStroke, 0, 1);
    s.rainbowSpeed = get("RainbowSpeed", s.rainbowSpeed, 1, 50);
    return s;
}

} // namespace

Settings& Current()
{
    static Settings s = Load();
    return s;
}

void Save()
{
    const Settings& s = Current();
    std::ofstream out(File(), std::ios::trunc);
    out << "Spectrum=" << int(s.spectrum) << "\nVU=" << int(s.vu) << "\nScopes=" << int(s.scopes) << "\nSpectrumOpacity=" << s.opacity
        << "\nHeight=" << s.height << "\nColours=" << s.colours << "\nTextEffect=" << s.textEffect
        << "\nTextGlow=" << s.textGlow << "\nTextGlowWidth=" << s.textGlowWidth
        << "\nTextGlowStroke=" << int(s.textGlowStroke) << "\nRainbowSpeed=" << s.rainbowSpeed << "\n";
#ifdef __EMSCRIPTEN__
    web::SyncFS();
#endif
}

} // namespace viz
