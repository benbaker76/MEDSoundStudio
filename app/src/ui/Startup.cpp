#include "ui/Startup.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace ui {

namespace {
std::vector<std::pair<int, void (*)()>>& List()
{
    static std::vector<std::pair<int, void (*)()>> list;   // static-init order safe
    return list;
}
} // namespace

Startup::Startup(int order, void (*fn)())
{
    List().emplace_back(order, fn);
}

void RunStartups()
{
    auto list = List();
    std::stable_sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [order, fn] : list)
        fn();
}

} // namespace ui
