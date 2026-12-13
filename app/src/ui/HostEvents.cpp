#include "ui/HostEvents.h"

#include <map>
#include <vector>

namespace ui {

namespace {
std::map<med::MainMsg, std::vector<std::function<void(uintptr_t, intptr_t)>>> g_main;
std::map<med::InstrWindow, std::vector<std::function<void(med::InstrMsg, uintptr_t, intptr_t)>>> g_instr;
std::map<int, std::vector<std::function<void(uint32_t, uintptr_t, intptr_t)>>> g_window;
std::vector<std::function<void(int, bool)>> g_refresh;
std::vector<std::function<void(int, int)>> g_spin;
TrackerHooks g_tracker;
} // namespace

void OnMainMsg(med::MainMsg msg, std::function<void(uintptr_t, intptr_t)> fn) { g_main[msg].push_back(std::move(fn)); }
void OnInstrMsg(med::InstrWindow w, std::function<void(med::InstrMsg, uintptr_t, intptr_t)> fn)
{
    g_instr[w].push_back(std::move(fn));
}
void OnWindowMsg(int id, std::function<void(uint32_t, uintptr_t, intptr_t)> fn) { g_window[id].push_back(std::move(fn)); }
void OnRefreshControl(std::function<void(int, bool)> fn) { g_refresh.push_back(std::move(fn)); }
void OnSetSpinPos(std::function<void(int, int)> fn) { g_spin.push_back(std::move(fn)); }
TrackerHooks& Tracker() { return g_tracker; }

namespace dispatch {
void MainMsg(med::MainMsg msg, uintptr_t w, intptr_t l)
{
    auto it = g_main.find(msg);
    if (it != g_main.end())
        for (auto& fn : it->second)
            fn(w, l);
}
void InstrMsg(med::InstrWindow win, med::InstrMsg msg, uintptr_t w, intptr_t l)
{
    auto it = g_instr.find(win);
    if (it != g_instr.end())
        for (auto& fn : it->second)
            fn(msg, w, l);
}
void WindowMsg(int id, uint32_t msg, uintptr_t w, intptr_t l)
{
    auto it = g_window.find(id);
    if (it != g_window.end())
        for (auto& fn : it->second)
            fn(msg, w, l);
}
void RefreshControl(int id, bool reinit)
{
    for (auto& fn : g_refresh)
        fn(id, reinit);
}
void SetSpinPos(int id, int pos)
{
    for (auto& fn : g_spin)
        fn(id, pos);
}
} // namespace dispatch

} // namespace ui
