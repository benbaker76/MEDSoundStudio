#include "framework/HelpTexts.h"

#include "App.h"
#include "generated/HelpData.h"
#include "ui/Startup.h"

#include <med/ConfigSetting.h>
#include <med/Host.h>

#include <SDL3/SDL.h>

#include <filesystem>
#include <map>

namespace framework {

namespace {

std::map<int, std::string> g_balloons;   // g_app+472
std::map<int, std::string> g_topics;     // g_app+504
bool g_statusHelp = false;               // SB_SIMPLE on
std::string g_statusBefore;

std::string HtmDir()
{
    const char* base = SDL_GetBasePath();
    return std::string(base ? base : "") + "htm/";
}

bool OpenFile(const std::string& path)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
        return false;
    return SDL_OpenURL(("file://" + path).c_str());
}

} // namespace

// 0x4B72A0
void LoadBalloonTexts(int resId)
{
    med::debugTrace("Trying to load balloon text, id = %d\n", resId);
    // both resources are in the one generated table; 700 loads them
    if (resId != 700 && resId != 701)
        return;
    for (const generated::IdText& t : generated::BalloonTexts())
        g_balloons.emplace(t.id, t.text);   // insert: an id already there stays
}

// 0x4B5BC0
const char* GetBalloonText(int ctrlId)
{
    auto it = g_balloons.find(ctrlId);
    return it == g_balloons.end() ? nullptr : it->second.c_str();
}

// 0x4B7550
void LoadHelpTopics()
{
    for (const generated::IdText& t : generated::HelpTopics())
        if (t.text && *t.text)
            g_topics.emplace(t.id, t.text);
}

// 0x4B5C40
const char* GetHelpTopic(int windowId)
{
    auto it = g_topics.find(windowId);
    return it == g_topics.end() ? nullptr : it->second.c_str();
}

// 0x450480
bool TooltipsEnabled()
{
    try {
        return med::g_cfgShowBalloonHelp.getBool();   // boost::any_cast<bool>
    } catch (...) {
        return false;
    }
}

void ShowHelpTopic(int dialogId)
{
    med::debugTrace("WM_HELP for dialog %d\n", dialogId);
    const std::string dir = HtmDir();
    std::string topic;
    if (const char* t = GetHelpTopic(dialogId))
        topic = t;
    med::debugTrace("Trying to display help topic %s\n", (dir + "MED.chm::/" + topic).c_str());
    // a topic may list two pages ("Pee_tr_2.htm,Pee_tr_3.htm"): the first
    const std::string first = topic.substr(0, topic.find(','));
    if (!first.empty() && OpenFile(dir + first))
        return;
    if (OpenFile(dir + "MED.chm"))
        return;
    SetStatus("Help: " + dir + "MED.chm" + (first.empty() ? "" : " (" + first + ")") + " is not there");
}

void ShowHelpContext(unsigned contextId)
{
    (void)contextId;   // the page of a context id is only known to MED.chm
    if (!OpenFile(HtmDir() + "MED.chm"))
        SetStatus("Help: " + HtmDir() + "MED.chm is not there");
}

std::string StatusHelpText(int id)
{
    for (const generated::CtrlHelp& h : generated::CommandHelp())
        if (h.id == id)
            return med::loadStr(h.statusString);
    return {};
}

// 0x4A9CF0
void SetStatusHelpForId(int id)
{
    if (id == 0xFFFF) {   // SB_SIMPLE off: the parts come back
        if (g_statusHelp)
            SetStatus(g_statusBefore);
        g_statusHelp = false;
        return;
    }
    if (!g_statusHelp && TheApp().ui)
        g_statusBefore = std::string((*TheApp().ui)->get_status_text());
    g_statusHelp = true;
    SetStatus(StatusHelpText(id));
}

// 0x4A9C70
std::string LookupCtrlName(int id)
{
    for (const generated::CtrlHelp& h : generated::CommandHelp())
        if (h.id == id)
            return med::loadStr(h.nameString ? h.nameString : h.statusString);
    return {};
}

// OctaMEDApp's constructor loaded them (app.c: loadBalloonTexts(700),
// loadBalloonTexts(701); loadHelpTopics).
MED_UI_STARTUP(2)
{
    LoadBalloonTexts(700);
    LoadBalloonTexts(701);
    LoadHelpTopics();
}

} // namespace framework
