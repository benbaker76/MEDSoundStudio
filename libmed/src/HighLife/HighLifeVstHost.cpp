// CHighLife's VST hosting (upstream HighLifeVstHost.cpp, not built): a VST
// instrument loaded inside HighLife, played live through it, and "frozen":
// sampled across the keyboard into a program's zones (the Generate button),
// which is how .hilife instruments of VST synths were made.
//
// libmed's own, on med::VSTPlugin: upstream LoadLibrary'd the DLL and gave
// it HighLife's own audioMaster (null in MED, which embedded CHighLife with
// audioMaster = 0), drew the plugin's editor in a Win32 window, and froze in
// one blocking loop. Here the plugin is a VSTPlugin (MED's host callback,
// its library sharing, its editor window: the app's VstUi), the choice of
// plugin is a menu of the VST instruments MED found (and Browse...), and
// the freezer runs one zone per editor tick (Step), so the window shows its
// progress and the program keeps running. The freezer's arithmetic is
// upstream's (Copyright (c) discoDSP, BSD licence: third_party/highlife).
//
// Live: notes reach the plugin from the adapter's noteOn / noteOff (MED's
// 0x416EA0 queued 0x90 key vel for it), its output is HighLife's output
// buffers, which Mixer::fillBuffer adds to the mix (hostedPluginActive).
#include "HighLifeDefines.h"
#include "Highlife.h"
#include "HighLifeEditor.h"

#include "HighLife/HighLifeHost.h"
#include "HighLife/HighLifeWin32.h"
#include "Vst/VSTPlugin.h"
#include "med/FXEngine.h"
#include "med/VstUi.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr float kFreezeRate = 44100.0f;   // FREEZE_SR (MED: effSetSampleRate 44100.0)
constexpr int kFreezeBlock = 256;

// The freezer's state between ticks (upstream's loop variables).
struct Freeze {
    int vstiProgram = 0;      // the plugin's program at the start
    int hlProgram = 0;        // HighLife's
    int prgSplits = 1;
    int lowKey = 0, highKey = 0, keyStep = 1;
    int velSplits = 1, velRange = 128;
    int kbdDivisions = 1;
    int numSamples = 0, numChannels = 1;
    int program = 0;          // i: the program being frozen
    bool programReady = false;
    int key = 0, vel = 0;     // ck, cv: the next zone
    int zone = 0;             // pzi
    int32_t samplePos = 0;
};

struct Hosted {
    std::unique_ptr<med::VSTPlugin> plugin;
    std::unique_ptr<Freeze> freeze;
    std::vector<std::vector<float>> ins, outs;   // process buffers
    std::vector<float*> inPtrs, outPtrs;
};

std::map<CHighLife*, Hosted> g_hosted;

Hosted* Find(CHighLife* h)
{
    auto it = g_hosted.find(h);
    return (it != g_hosted.end() && it->second.plugin) ? &it->second : nullptr;
}

void Buffers(Hosted& x, int frames)
{
    const int ni = std::max(1, int(x.plugin->numInputs()));
    const int no = std::max(1, int(x.plugin->numOutputs()));
    x.ins.resize(size_t(ni));
    x.outs.resize(size_t(no));
    x.inPtrs.resize(size_t(ni));
    x.outPtrs.resize(size_t(no));
    for (int i = 0; i < ni; ++i) {
        x.ins[size_t(i)].assign(size_t(frames), 0.0f);
        x.inPtrs[size_t(i)] = x.ins[size_t(i)].data();
    }
    for (int o = 0; o < no; ++o) {
        x.outs[size_t(o)].assign(size_t(frames), 0.0f);
        x.outPtrs[size_t(o)] = x.outs[size_t(o)].data();
    }
}

void Midi(med::VSTPlugin& p, uint8_t status, uint8_t d1, uint8_t d2)
{
    VstMidiEvent ev{};
    ev.type = kVstMidiType;
    ev.byteSize = int32_t(sizeof ev);
    ev.midiData[0] = char(status);
    ev.midiData[1] = char(d1);
    ev.midiData[2] = char(d2);
    p.sendMidiEvent(&ev);
}

std::string ProgramName(med::VSTPlugin& p)
{
    char buf[256] = {};
    if (AEffect* e = p.aeffect())
        e->dispatcher(e, effGetProgramName, 0, 0, buf, 0.0f);
    return buf;
}

// The plugin loaded (host_instance_vst's set-up after the entry call).
bool Install(CHighLife& h, HWND hwnd, std::unique_ptr<med::VSTPlugin> p)
{
    h.host_instance_free();
    if (!p || !p->aeffect()) {
        MessageBox(hwnd, "Host Error #3: Plugin's entry function failed.", "discoDSP HighLife", MB_OK | MB_ICONERROR);
        return false;
    }
    p->setParentWindow(med::vstUi().mainWindow());
    p->setSampleRate(h.getSampleRate());
    p->setBlockSize(std::max<int32_t>(512, h.getBlockSize()));
    p->resume();
    h.host_plug = p->aeffect();
    Hosted& x = g_hosted[&h];
    x.plugin = std::move(p);
    x.freeze.reset();
    h.host_plug_can_process = true;   // allow plug process
    h.user_route_midi = 1;            // allow midi thru
    h.gui_refresh();
    return true;
}

// ---- the freezer (upstream host_generate_preset, a zone per step) -------------------

// The program `f.program` set up: the plugin's program selected, HighLife's
// initialised with the zones the keyboard and velocity splits make.
bool BeginProgram(CHighLife& h, Hosted& x, Freeze& f)
{
    AEffect* e = x.plugin->aeffect();
    const int vstiPrg = f.vstiProgram + f.program;
    const int hlPrg = f.hlProgram + f.program;
    if (f.program >= f.prgSplits || vstiPrg >= e->numPrograms || hlPrg >= NUM_PROGRAMS)
        return false;
    h.user_program = hlPrg;
    e->dispatcher(e, effSetProgram, 0, vstiPrg, nullptr, 0.0f);
    hlf_Program* prog = &h.bank.program[hlPrg];
    prog->init();
    const std::string name = ProgramName(*x.plugin);
    std::snprintf(prog->name, sizeof prog->name, "%s", name.c_str());
    prog->numZones = f.kbdDivisions * f.velSplits;
    prog->pZones = new hlf_Zone[size_t(prog->numZones)];
    for (int z = 0; z < prog->numZones; ++z) {
        hlf_Zone* pz = &prog->pZones[z];
        pz->init(&h.bank.defaultZone);
        pz->allocWave(f.numChannels, f.numSamples);
        pz->pWave->sample_rate = int(kFreezeRate);
        pz->pWave->setNumTicks();
        pz->pWave->loop_start = (f.numSamples * 2) / 3;
        pz->pWave->loop_end = f.numSamples - 4;
        pz->pWave->loop_mode = 1;
    }
    f.zone = 0;
    f.key = f.lowKey;
    f.vel = 0;
    f.programReady = true;
    return true;
}

// One process() block into x.outs.
void Render(Hosted& x, Freeze& f)
{
    for (auto& b : x.ins)
        std::fill(b.begin(), b.end(), 0.0f);
    for (auto& b : x.outs)
        std::fill(b.begin(), b.end(), 0.0f);
    x.plugin->process(f.samplePos, x.inPtrs.data(), x.outPtrs.data(), kFreezeBlock);
    f.samplePos += kFreezeBlock;
}

// The zone at f.key / f.vel: note on, numSamples rendered into its wave,
// loop crossfade and normalisation, note off, rendered on until silence.
void FreezeZone(CHighLife& h, Hosted& x, Freeze& f)
{
    hlf_Program* prog = &h.bank.program[h.user_program];
    h.user_sed_zone = f.zone;
    hlf_Zone* pz = &prog->pZones[f.zone++];
    pz->lo_input_range.midi_key = f.key;
    pz->hi_input_range.midi_key = f.key + (f.keyStep - 1);
    pz->lo_input_range.midi_vel = f.vel;
    pz->hi_input_range.midi_vel = f.vel + (f.velRange - 1);
    pz->midi_root_key = f.key + f.keyStep / 2;
    char note[8] = {};
    h.gui_format_note(pz->midi_root_key, note);
    std::snprintf(pz->name, sizeof pz->name, "%s %s", prog->name, note);
    std::snprintf(pz->pWave->path, sizeof pz->pWave->path, "Not Available");

    for (int s = 0; s < pz->pWave->num_samples; s += kFreezeBlock) {
        if (s == 0)
            Midi(*x.plugin, 0x90, uint8_t(pz->midi_root_key), uint8_t(pz->hi_input_range.midi_vel));
        Render(x, f);
        const int n = std::min(kFreezeBlock, pz->pWave->num_samples - s);
        for (int o = 0; o < f.numChannels && o < int(x.outs.size()); ++o)
            std::memcpy(pz->pWave->data[o]->pBuf + WAVE_PAD + s, x.outs[size_t(o)].data(), size_t(n) * sizeof(float));
    }
    for (int o = 0; o < pz->pWave->num_channels; ++o) {
        h.sed_crossfade_loop_convenient(pz->pWave->data[o]->pBuf + WAVE_PAD, pz->pWave->loop_start,
                                        pz->pWave->loop_end - pz->pWave->loop_start);
        if (h.user_normalization)
            h.sed_normalize(pz->pWave->data[o]->pBuf + WAVE_PAD, pz->pWave->num_samples);
    }
    h.wave_counter++;

    // note off; render until silence (a stuck note: all off after 60 s)
    Midi(*x.plugin, 0x80, uint8_t(pz->midi_root_key), 64);
    const int maxLoud = 44100 * 60;
    for (int silent = 0;;) {
        silent += kFreezeBlock;
        if (silent > maxLoud) {
            Midi(*x.plugin, 0xB0, 120, 1);
            Midi(*x.plugin, 0xB0, 123, 1);
        }
        Render(x, f);
        bool loud = false;
        for (const auto& b : x.outs)
            for (float v : b)
                if (std::fabs(v) > 0.0001f)
                    loud = true;
        if (!loud || silent > maxLoud)
            break;
    }
}

// The end of a freeze: the plugin's and HighLife's programs and the live
// rate back; the editor shows the first zone.
void EndFreeze(CHighLife& h, Hosted& x)
{
    Freeze& f = *x.freeze;
    AEffect* e = x.plugin->aeffect();
    e->dispatcher(e, effSetProgram, 0, f.vstiProgram, nullptr, 0.0f);
    h.user_program = f.hlProgram;
    x.plugin->setSampleRate(h.getSampleRate());
    x.plugin->setBlockSize(std::max<int32_t>(512, h.getBlockSize()));
    x.freeze.reset();
    h.user_sed_adapt = 1;
    h.user_sed_zone = 0;
    h.wave_processing = 2;
    h.host_plug_can_process = true;
}

} // namespace

// ============================================================================
// CHighLife's host_* members

bool CHighLife::host_instance_vst(HWND const hwnd, char* dll_path)
{
    if (!dll_path || !*dll_path)
        return false;
    const std::string path = dll_path;
    const std::string name = std::filesystem::path(path).stem().string();
    return Install(*this, hwnd, std::make_unique<med::VSTPlugin>(name, path));
}

// The VSTi button: a menu of the VST instruments MED found (Settings > VST
// System), and Browse... for a plugin file.
void CHighLife::host_open_vst_dialog(HWND const hwnd)
{
#ifdef __EMSCRIPTEN__
    MessageBox(hwnd, "VST instruments cannot be hosted in the web version.", "discoDSP HighLife",
               MB_OK | MB_ICONINFORMATION);
#else
    const med::hlgui::Host& host = med::hlwin::TheHost();
    if (!host.popupMenu)
        return;
    med::FXEngine* engine = med::fxengine_ref();
    std::vector<std::string> names = engine ? engine->instrumentNames() : std::vector<std::string>{};
    if (engine)
        med::fxengine_unref();
    constexpr int kBrowse = 0x7FFF;
    std::vector<med::hlgui::MenuItem> items;
    for (size_t i = 0; i < names.size(); ++i)
        items.push_back({names[i], int(i) + 1});
    if (names.empty())
        items.push_back({"(no VST instruments found: Settings > VST System)", 0});
    items.push_back({"", 0, true});
    items.push_back({"Browse...", kBrowse});
    POINT at{};
    GetCursorPos(&at);
    CHighLife* self = this;
    // (the editor's window goes before its instance: closeEditor in
    // ~HighLifeInstrument)
    host.popupMenu(items, int(at.x), int(at.y), [self, hwnd, names](int id) {
        if (!IsWindow(hwnd))
            return;
        if (id == kBrowse) {
            const med::hlgui::Host& h = med::hlwin::TheHost();
            if (!h.fileDialog)
                return;
            med::hlgui::FileRequest r;
            r.title = "discoDSP HighLife - Load Plugin";
#if defined(_WIN32)
            r.filters = {{"VST Plugins", "*.dll"}};
#elif defined(__APPLE__)
            r.filters = {{"VST Plugins", "*.vst"}};
#else
            r.filters = {{"VST Plugins", "*.so"}};
#endif
            h.fileDialog(r, [self, hwnd](std::vector<std::string> paths) {
                if (paths.empty() || !IsWindow(hwnd))
                    return;
                std::vector<char> path(paths[0].begin(), paths[0].end());
                path.push_back(0);
                self->host_instance_vst(hwnd, path.data());
                InvalidateRect(hwnd, nullptr, FALSE);
            });
            return;
        }
        if (id <= 0 || size_t(id) > names.size())
            return;
        med::FXEngine* engine = med::fxengine_ref();
        med::FXPlugin* fx = engine ? engine->createPlugin(names[size_t(id - 1)]) : nullptr;
        if (engine)
            med::fxengine_unref();
        std::unique_ptr<med::VSTPlugin> p(dynamic_cast<med::VSTPlugin*>(fx));
        if (fx && !p)
            delete fx;
        Install(*self, hwnd, std::move(p));
        InvalidateRect(hwnd, nullptr, FALSE);
    });
#endif
}

void CHighLife::host_instance_free(void)
{
    auto it = g_hosted.find(this);
    if (it != g_hosted.end()) {
        host_plug_can_process = false;
        host_close_plugin_editor();
        if (it->second.plugin)
            it->second.plugin->suspend();
        g_hosted.erase(it);   // the VSTPlugin: effClose, the library released
    }
    host_plug_queue_size = 0;
    host_plug = NULL;
    gui_refresh();
}

void CHighLife::host_plug_midi_send(UCHAR md0, UCHAR md1, UCHAR md2, UCHAR, int const)
{
    if (Hosted* x = Find(this))
        Midi(*x->plugin, md0, md1, md2);
}

// The Generate button: checks the key range / step, asks about the memory,
// then freezes a zone per editor tick (med::hlhost::Step).
void CHighLife::host_generate_preset(HWND hwnd)
{
    Hosted* x = Find(this);
    if (!x || x->freeze)
        return;
    AEffect* e = x->plugin->aeffect();
    Freeze f;
    f.lowKey = user_low_keyboa;
    f.highKey = user_hig_keyboa;
    f.keyStep = std::max(1, user_ste_keyboa);
    const int kbdRange = (user_hig_keyboa + 1) - user_low_keyboa;
    // TODO (upstream): remove this crappy restriction
    if ((kbdRange % f.keyStep) != 0 || kbdRange < f.keyStep) {
        MessageBox(hwnd,
                   "Invalid Key Range/Step Settings\nPlease make sure that the number of semitones in the selected "
                   "range is a multiple of the selected step size",
                   "discoDSP HighLife", MB_OK | MB_ICONERROR);
        return;
    }
    f.kbdDivisions = kbdRange / f.keyStep;
    f.velSplits = std::max(1, user_vel_splits);
    f.velRange = 128 / f.velSplits;
    f.prgSplits = std::max(1, user_prg_splits);
    const int tempSize = int(double(user_split_time) * double(getSampleRate()));
    f.numSamples = (tempSize / kFreezeBlock) * kFreezeBlock;
    // HighLife's voices play two channels: the plugin's first two outputs
    f.numChannels = std::clamp(int(e->numOutputs), 1, 2);
    const int waveTotal = f.prgSplits * f.kbdDivisions * f.velSplits;
    const double megas = double(tempSize) * sizeof(float) * waveTotal * f.numChannels / 1048576.0;
    char buf[1024];
    std::snprintf(buf, sizeof buf,
                  "Freezer Operation Will Take %.1f Megabytes In Total (About %.1f Megabytes Per Frozen Program).",
                  megas, megas / double(f.prgSplits));
    if (MessageBox(hwnd, buf, "discoDSP HighLife", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
        return;
    if (f.numSamples <= 0)
        return;

    // off process, off midi routing; the plugin at the freeze rate
    host_plug_can_process = false;
    user_route_midi = 0;
    x->plugin->setSampleRate(kFreezeRate);
    x->plugin->setBlockSize(kFreezeBlock);
    Buffers(*x, kFreezeBlock);
    f.vstiProgram = int(e->dispatcher(e, effGetProgram, 0, 0, nullptr, 0.0f));
    f.hlProgram = user_program;
    wave_counter = 0;
    wave_total = waveTotal;
    std::snprintf(wave_buf, sizeof wave_buf, "Freezing... %.1f%%", 0.0f);
    wave_processing = 1;
    x->freeze = std::make_unique<Freeze>(f);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void CHighLife::host_open_plugin_editor(HWND const)
{
    if (Hosted* x = Find(this))
        x->plugin->showEditor(true);
}

void CHighLife::host_close_plugin_editor(void)
{
    if (Hosted* x = Find(this))
        if (x->plugin->isEditorOpen())
            x->plugin->showEditor(false);
}

// The plugin's output added to HighLife's (psamplesl / psamplesr): its
// outputs alternately left and right, a mono one to both.
void CHighLife::host_process_mix(float* psamplesl, float* psamplesr, int const num_samples)
{
    Hosted* x = Find(this);
    if (!x || !host_plug_can_process || num_samples <= 0)
        return;
    if (x->outs.empty() || int(x->outs[0].size()) < num_samples)
        Buffers(*x, num_samples);
    for (auto& b : x->ins)
        std::fill(b.begin(), b.end(), 0.0f);
    for (auto& b : x->outs)
        std::fill(b.begin(), b.end(), 0.0f);
    x->plugin->process(0, x->inPtrs.data(), x->outPtrs.data(), num_samples);
    const int no = int(x->plugin->numOutputs());
    for (int o = 0; o < no && o < int(x->outs.size()); ++o) {
        const float* src = x->outs[size_t(o)].data();
        for (int s = 0; s < num_samples; ++s) {
            if (no == 1) {
                psamplesl[s] += src[s];
                psamplesr[s] += src[s];
            } else {
                ((o & 1) ? psamplesr : psamplesl)[s] += src[s];
            }
        }
    }
}

// ============================================================================
// The adapter's side

namespace med::hlhost {

bool Active(CHighLife* h)
{
    return h && h->host_plug && h->host_plug_can_process && Find(h);
}

void SendMidi(CHighLife* h, uint8_t status, uint8_t data1, uint8_t data2)
{
    if (Active(h) && h->user_route_midi)
        if (Hosted* x = Find(h))
            Midi(*x->plugin, status, data1, data2);
}

bool Freezing(CHighLife* h)
{
    Hosted* x = Find(h);
    return x && x->freeze;
}

void Step(CHighLife* h, HWND editor)
{
    Hosted* x = Find(h);
    if (!x || !x->freeze)
        return;
    Freeze& f = *x->freeze;
    if (!f.programReady && !BeginProgram(*h, *x, f)) {
        EndFreeze(*h, *x);
    } else {
        FreezeZone(*h, *x, f);
        std::snprintf(h->wave_buf, sizeof h->wave_buf, "Freezing... %.1f%%",
                      double(h->wave_counter) * 100.0 / double(std::max(1, h->wave_total)));
        f.vel += f.velRange;
        if (f.vel >= 128) {
            f.vel = 0;
            f.key += f.keyStep;
            if (f.key > f.highKey) {
                ++f.program;
                f.programReady = false;
                if (f.program >= f.prgSplits)
                    EndFreeze(*h, *x);
            }
        }
    }
    InvalidateRect(editor, nullptr, FALSE);
    if (!x->freeze) {
        // ask for free plug (upstream asked inside its loop; here the answer
        // comes later)
        const med::hlgui::Host& host = med::hlwin::TheHost();
        if (host.messageBox)
            host.messageBox("Unload VSTi?", "discoDSP Highlife", MB_YESNO | MB_ICONINFORMATION, [h, editor](int a) {
                if (!g_hosted.count(h))
                    return;   // unloaded (or the instrument gone) meanwhile
                if (a == IDYES)
                    h->host_instance_free();
                InvalidateRect(editor, nullptr, FALSE);
            });
    }
}

void StopFreeze(CHighLife* h)
{
    if (Hosted* x = Find(h))
        if (x->freeze)
            EndFreeze(*h, *x);
}

void Release(CHighLife* h)
{
    if (h && g_hosted.count(h))
        h->host_instance_free();
}

} // namespace med::hlhost
