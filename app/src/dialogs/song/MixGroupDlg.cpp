#include "dialogs/song/MixGroupDlg.h"

#include "LangStrings.h"
#include "ui/PopupMenu.h"

#include <med/FXEngine.h>
#include <med/FXPlugin.h>
#include <med/MixGroup.h>
#include <med/MixGroupFX.h>

#include <SDL3/SDL.h>

#include <cstdio>

namespace song {

namespace {

constexpr int kGroups = 1286, kTracks = 1291, kFxType = 1292, kPlugins = 0x5FF, kAdd = 0x600, kRemove = 0x601,
              kEdit = 0x602;
// Template indices of the controls after 1292 that updateEffectControls
// showed / hid (GetWindow(GW_HWNDNEXT) x 6: "Echo Rate:", 1293, 1294,
// "(ms)", "Echo Depth:", 1295).
constexpr int kEchoFirst = 12, kEchoCount = 6;

int g_selectedPluginSlot = -1;   // 0xD52D54

med::MixGroupList* Groups()
{
    med::SubSong* ss = CurSubSong();
    return ss ? ss->mixGroups.get() : nullptr;
}

med::MixGroup* CurGroup()
{
    med::MixGroupList* l = Groups();
    return l ? l->group(unsigned(l->curGroup)) : nullptr;
}

std::string Fmt(const char* f, long n, const std::string& s)
{
    char buf[92];
    std::snprintf(buf, sizeof buf, f, n, s.c_str());
    return buf;
}

} // namespace

// 0x45D740
MixGroupDlg::MixGroupDlg() : CtrlDescDialog(146, {})
{
    SetModal(false);
    table_ = Table();
}

// 0x45E780
void MixGroupDlg::FillGroupList()
{
    med::MixGroupList* l = Groups();
    if (!l)
        return;
    std::vector<std::string> items;
    for (size_t i = 0; i < l->groups.size(); i++)
        items.push_back(Fmt("%02ld: %s", long(i + 1), l->groups[i]->name));
    SetItems(kGroups, items);
    SetCurSel(kGroups, l->curGroup);
}

// 0x45DC50: the list box is LBS_MULTIPLESEL; Slint's list box selects one
// item, so a track's membership is a "[x]" in its text and a click toggles it.
void MixGroupDlg::FillTrackList()
{
    med::SubSong* ss = CurSubSong();
    med::MixGroupList* l = Groups();
    if (!ss || !l)
        return;
    std::vector<std::string> items;
    const bool on = l->curGroup != 0;
    for (int t = 0; t < ss->numTracks && t < med::MaxTracks; t++) {
        const bool sel = on && l->trackGroup[size_t(t)] == l->curGroup;   // 0x45DD00: LB_SETSEL
        items.push_back(std::string(sel ? "[x] " : "[  ] ") + Fmt("%02ld: %s", long(t + 1), ss->trackName[size_t(t)]));
    }
    SetItems(kTracks, items);
    SetCurSel(kTracks, -1);
}

// 0x45EA40
void MixGroupDlg::FillPluginList()
{
    med::MixGroup* g = CurGroup();
    if (!g || !g->fx)
        return;
    std::vector<std::string> items;
    {
        std::lock_guard<std::recursive_mutex> lock(g->fx->pluginLock);
        for (const auto& p : g->fx->plugins)
            items.push_back(p ? p->name() : std::string("???"));
    }
    SetItems(kPlugins, items);
    g_selectedPluginSlot = -1;
}

// 0x45F0F0
int MixGroupDlg::UpdateEffectControls(bool* enable)
{
    *enable = CurSong() != nullptr;
    med::MixGroup* g = CurGroup();
    if (!*enable || !g)
        return 0;
    bool echo = true, chain = false;
    if (g->effectType == int(med::MixEffect::VstChain)) {
        *enable = false;
        echo = false;
        chain = true;
        FillPluginList();
    }
    for (int i = 0; i < kEchoCount; i++)
        ShowControlAt(kEchoFirst + i, echo);
    ShowControl(kPlugins, chain);
    ShowControl(kAdd, chain);
    ShowControl(kRemove, chain);
    ShowControl(kEdit, chain);
    if (g->effectType == 0)
        *enable = false;
    return g->delayMs;
}

// 0x45F620
void MixGroupDlg::AddPluginMenu()
{
    med::MixGroup* g = CurGroup();
    if (!g || !g->fx)
        return;
    std::vector<std::string> names;
    if (g->fx->fxEngine)
        names = g->fx->fxEngine->effectNames();
    std::vector<ui::MenuItem> items;
    for (size_t i = 0; i < names.size(); i++) {
        ui::MenuItem it;
        it.id = int(i) + 1;
        it.text = names[i];
        items.push_back(std::move(it));
    }
    // TrackPopupMenuEx under the '+' button: here at the pointer
    float x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    ui::PopupMenu(items, x, y, [this, names](int id) {
        if (id <= 0 || size_t(id) > names.size())
            return;
        med::MixGroup* grp = CurGroup();
        if (!grp || !grp->fx)
            return;
        const int slot = grp->fx->addPlugin(names[size_t(id) - 1]);
        FillPluginList();
        g_selectedPluginSlot = slot;
        RefreshAllOpen();
    });
}

// 0x45EC10: the selected plug-in's editor closed, suspended if resumed,
// deleted, its slot removed.
void MixGroupDlg::RemovePlugin()
{
    med::MixGroup* g = CurGroup();
    if (!g || !g->fx)
        return;
    med::MixGroupFX& fx = *g->fx;
    {
        std::lock_guard<std::recursive_mutex> lock(fx.pluginLock);
        const int s = g_selectedPluginSlot;
        if (s == -1 || unsigned(s) >= fx.plugins.size())
            return;
        if (fx.plugins[size_t(s)])
            fx.plugins[size_t(s)]->showEditor(false);
        if (unsigned(s) < fx.slotResumed.size() && fx.slotResumed[size_t(s)] && fx.plugins[size_t(s)])
            fx.plugins[size_t(s)]->suspend();
        fx.plugins.erase(fx.plugins.begin() + s);
        auto eraseAt = [s](std::vector<int32_t>& v) {
            if (unsigned(s) < v.size())
                v.erase(v.begin() + s);
        };
        eraseAt(fx.slotSampleRate);
        eraseAt(fx.slotResumed);
        eraseAt(fx.slotInitialised);
        eraseAt(fx.slotBlockSize);
        if (unsigned(g_selectedPluginSlot) >= fx.plugins.size())
            g_selectedPluginSlot = int(fx.plugins.size()) - 1;
    }
    const int keep = g_selectedPluginSlot;
    FillPluginList();
    g_selectedPluginSlot = keep;
}

// 0x45EF70: the selected plug-in's editor shown / hidden.
void MixGroupDlg::EditPlugin()
{
    med::MixGroup* g = CurGroup();
    if (!g || !g->fx)
        return;
    std::lock_guard<std::recursive_mutex> lock(g->fx->pluginLock);
    const int s = g_selectedPluginSlot;
    if (s == -1 || unsigned(s) >= g->fx->plugins.size() || !g->fx->plugins[size_t(s)])
        return;
    med::FXPlugin* p = g->fx->plugins[size_t(s)].get();
    p->showEditor(!p->isEditorOpen());
}

std::vector<CtrlDesc> MixGroupDlg::Table()
{
    auto song = [](bool* en) {
        *en = CurSong() != nullptr;
        return 0;
    };
    auto notMaster = [](bool* en) {   // 0x45D9A0 / 0x45D7E0
        med::MixGroupList* l = Groups();
        *en = CurSong() && l && l->curGroup != 0;
        return 0;
    };
    std::vector<CtrlDesc> t;
    CtrlDesc d;

    // 1286 the groups: 0x45D770 / LB_SETCURSEL / setCurrentGroup 0x45D7B0 / LB_GETCURSEL; init 0x45E880
    d.id = kGroups;
    d.type = CtrlList;
    d.get = [](bool* en) {
        med::MixGroupList* l = Groups();
        *en = CurSong() != nullptr;
        return l ? l->curGroup : 0;
    };
    d.put = [this](int) { FillGroupList(); };
    d.set = [](int v) {
        if (med::MixGroupList* l = Groups())
            l->setCurrentGroup(unsigned(v));
    };
    t.push_back(d);

    t.push_back(CtrlDesc::Button(1287, [] {   // 0x45D960: a new group before the current one
        med::MixGroupList* l = Groups();
        if (l && l->curGroup)
            l->insertGroup(unsigned(l->curGroup), "");
    }, notMaster));
    t.push_back(CtrlDesc::Button(1288, [] {   // 0x45D9E0
        if (med::MixGroupList* l = Groups())
            l->addGroup("");
    }, song));
    t.push_back(CtrlDesc::Button(kAdd, [this] { AddPluginMenu(); }, song));
    auto slotValid = [](bool* en) {   // 0x45F050
        med::MixGroup* g = CurGroup();
        *en = false;
        if (CurSong() && g && g->fx) {
            std::lock_guard<std::recursive_mutex> lock(g->fx->pluginLock);
            *en = g_selectedPluginSlot != -1 && unsigned(g_selectedPluginSlot) < g->fx->plugins.size();
        }
        return 0;
    };
    t.push_back(CtrlDesc::Button(kRemove, [this] { RemovePlugin(); }, slotValid));
    t.push_back(CtrlDesc::Button(kEdit, [this] { EditPlugin(); }, slotValid));
    t.push_back(CtrlDesc::Button(1289, [] {   // 0x45DA10
        med::MixGroupList* l = Groups();
        if (l && l->curGroup)
            l->removeGroup(unsigned(l->curGroup));
    }, notMaster));

    // 1290 the group's name (0x45E890 / 0x45E900, then fillGroupList)
    d = {};
    d.id = 1290;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        med::MixGroupList* l = Groups();
        *en = CurSong() && l && l->curGroup != 0;
        med::MixGroup* g = CurGroup();
        return g ? g->name : std::string();
    };
    d.setText = [this](const std::string& s) {
        if (med::MixGroup* g = CurGroup())
            g->setName(s);
        FillGroupList();
    };
    t.push_back(d);

    // 1291 the tracks (0x45D7E0 / 0x45DD00 / 0x45DD90; init 0x45DE30)
    d = {};
    d.id = kTracks;
    d.type = CtrlCustom;
    d.get = notMaster;
    d.put = [this](int) { FillTrackList(); };
    // 0x45DD90 (the reader, LB_GETSEL per track): a track joins the current
    // group when selected, goes back to group 0 when not. The click toggles.
    d.onNotify = [this] {
        med::MixGroupList* l = Groups();
        const int tr = CurSel(kTracks);
        if (!l || l->curGroup == 0 || tr < 0 || tr >= med::MaxTracks)
            return;
        if (l->trackGroup[size_t(tr)] == l->curGroup)
            l->setTrackGroup(tr, 0);
        else
            l->setTrackGroup(tr, unsigned(l->curGroup));
        FillTrackList();
    };
    t.push_back(d);

    // 1292 the effect (0x45E970 / setEchoType 0x45E9E0; init 0x45D830: texts 466, 467, 468, 200, 201)
    d = {};
    d.id = kFxType;
    d.type = CtrlCombo;
    d.get = [](bool* en) {
        med::MixGroup* g = CurGroup();
        *en = CurSong() != nullptr;
        return g ? g->effectType : 0;
    };
    d.set = [](int v) {
        if (med::MixGroup* g = CurGroup())
            g->setEchoType(v);
    };
    d.init = [this] {
        SetItems(kFxType, {strings::Get(466), strings::Get(467), strings::Get(468), strings::Get(200), strings::Get(201)});
    };
    t.push_back(d);

    // 1293 / 1294 echo rate 1..32767 ms (updateEffectControls / 0x45F290)
    d = {};
    d.id = 1293;
    d.type = CtrlUnsigned;
    d.min = 1;
    d.max = 32767;
    d.get = [this](bool* en) { return UpdateEffectControls(en); };
    d.set = [](int v) {
        if (med::MixGroup* g = CurGroup())
            g->delayMs = uint16_t(v);
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1294));

    // 1295 echo depth (0x45F2F0 / 0x45F370; init fillEchoLevelCombo 0x45D900)
    d = {};
    d.id = 1295;
    d.type = CtrlCombo;
    d.get = [](bool* en) {
        med::MixGroup* g = CurGroup();
        *en = CurSong() != nullptr;
        if (!*en || !g)
            return 0;
        if (g->effectType == 4 || g->effectType == 0)
            *en = false;
        return int(g->echoLevel) - 1;
    };
    d.set = [](int v) {
        if (med::MixGroup* g = CurGroup())
            g->echoLevel = uint8_t(v + 1);
    };
    d.init = [this] { SetItems(1295, {"50 %", "25 %", "12.5 %", "6.25 %", "3.13 %", "1.56 %"}); };
    t.push_back(d);

    // 1296 / 1297 stereo separation -4..4 (0x45F3D0 / 0x45F440)
    d = {};
    d.id = 1296;
    d.type = CtrlSigned;
    d.min = -4;
    d.max = 4;
    d.get = [](bool* en) {
        med::MixGroup* g = CurGroup();
        *en = CurSong() != nullptr;
        return g ? int(g->stereoSep) : 0;
    };
    d.set = [](int v) {
        if (med::MixGroup* g = CurGroup())
            g->stereoSep = int8_t(v);
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1297));

    // 1314 the filter: "%s C: %ld R: %ld" (473; 470 LP / 471 HP / 472 BP) or 474 "Off" (0x45F4A0)
    d = {};
    d.id = 1314;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        *en = CurSong() != nullptr;
        med::MixGroup* g = CurGroup();
        if (!*en || !g)
            return {};
        char buf[23];
        if (g->filterOn) {
            const std::string type = g->filterType == 0   ? strings::Get(470)
                                     : g->filterType == 1 ? strings::Get(471)
                                     : g->filterType == 2 ? strings::Get(472)
                                                          : std::string();
            std::snprintf(buf, sizeof buf, strings::Get(473).c_str(), type.c_str(), long(g->cutoff), long(g->resonance));
        } else {
            std::snprintf(buf, sizeof buf, "%s", strings::Get(474).c_str());
        }
        return buf;
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Button(1313, [] {   // 0x45F5B0
        if (med::MixGroup* g = CurGroup())
            g->resetFilter();
        RefreshEverywhere(1314);
    }, song));

    // 1535 the plug-ins (0x45EBA0 / LB_SETCURSEL / 0x45D8C0 / LB_GETCURSEL; init fillPluginList)
    d = {};
    d.id = kPlugins;
    d.type = CtrlList;
    d.get = [this](bool* en) {
        *en = true;
        if (!CurSong())
            return -1;
        const int keep = g_selectedPluginSlot;
        FillPluginList();
        g_selectedPluginSlot = keep;
        return g_selectedPluginSlot;
    };
    d.set = [](int v) {
        g_selectedPluginSlot = v;
        RefreshEverywhere(kRemove);
        RefreshEverywhere(kEdit);
    };
    d.init = [this] { FillPluginList(); };
    t.push_back(d);
    return t;
}

} // namespace song
