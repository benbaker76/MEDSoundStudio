#include "ui/PopupMenu.h"

#include "App.h"
#include "Commands.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace ui {

namespace {

std::function<void(int)> g_picked;
bool g_bound = false;

std::string Clean(const std::string& t, std::string* shortcut)
{
    std::string out;
    const size_t tab = t.find('\t');
    const std::string body = tab == std::string::npos ? t : t.substr(0, tab);
    if (shortcut)
        *shortcut = tab == std::string::npos ? std::string() : t.substr(tab + 1);
    for (size_t i = 0; i < body.size(); i++) {
        if (body[i] == '&') {
            if (i + 1 < body.size() && body[i + 1] == '&')
                out += '&', i++;
            continue;
        }
        out += body[i];
    }
    return out;
}

// A command's menu icon (app/ui/icons/menu_icons.json), for the window
// theme in use; decoded once per command and theme.
slint::Image MenuIcon(int id)
{
    static std::map<std::pair<int, bool>, slint::Image> cache;
    const bool dark = (*TheApp().ui)->global<Win>().get_dark();
    auto key = std::make_pair(id, dark);
    auto it = cache.find(key);
    if (it != cache.end())
        return it->second;
    slint::Image img;
    if (const char* svg = generated::MenuIconSvg(id, dark))
        img = slint::Image::load_from_data(
            std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(svg), std::strlen(svg)), "svg");
    cache[key] = img;
    return img;
}

MenuEntry Entry(const MenuItem& m)
{
    MenuEntry e;
    std::string sc;
    e.id = slint::SharedString(std::to_string(m.id));
    e.text = slint::SharedString(Clean(m.text, &sc));
    e.shortcut = slint::SharedString(sc);
    e.enabled = m.enabled;
    e.checked = m.checked;
    e.separator = m.separator;
    e.submenu = !m.sub.empty();
    if (!m.separator)
        e.icon = MenuIcon(m.id);
    return e;
}

float Width(const std::vector<MenuItem>& items)
{
    size_t n = 8;
    for (const MenuItem& m : items)
        n = std::max(n, m.text.size() + 6);
    return std::min(420.0f, 7.5f * float(n) + 30.0f);
}

} // namespace

std::vector<MenuItem> MenuItems(std::span<const generated::MenuNode> nodes)
{
    std::vector<MenuItem> out;
    for (const generated::MenuNode& n : nodes) {
        MenuItem m;
        m.id = n.id;
        if (!n.text) {
            m.separator = true;
        } else {
            m.text = n.text;
            if (n.shortcut && *n.shortcut)
                m.text += std::string("\t") + n.shortcut;
        }
        if (n.count)
            m.sub = MenuItems({n.children, n.count});
        if (!m.separator && !n.count) {
            m.enabled = commands::Enabled(n.id);
            m.checked = commands::Checked(n.id);
        }
        out.push_back(std::move(m));
    }
    return out;
}

void PopupMenu(const std::vector<MenuItem>& items, float x, float y, std::function<void(int)> picked)
{
    const auto& g = (*TheApp().ui)->global<ContextMenu>();
    if (!g_bound) {
        g.on_activated([](slint::SharedString id) {
            const int n = std::atoi(std::string(id.data(), id.size()).c_str());
            auto fn = std::move(g_picked);
            g_picked = nullptr;
            if (fn)
                fn(n);
            else
                commands::Run(n);
            TheApp().dirty = true;
        });
        g_bound = true;
    }
    std::vector<MenuEntry> main, sub;
    const std::vector<MenuItem>* subItems = nullptr;
    // columns: a break starts the next one (Windows' MF_MENUBREAK)
    int column = 0, row = 0, rows = 0;
    bool columns = false;
    for (const MenuItem& m : items)
        columns = columns || m.columnBreak;
    for (const MenuItem& m : items) {
        if (columns && m.columnBreak && row > 0) {
            ++column;
            row = 0;
        }
        MenuEntry e = Entry(m);
        e.column = column;
        e.row = row++;
        rows = std::max(rows, row);
        main.push_back(std::move(e));
        if (!m.sub.empty() && !subItems && !columns)
            subItems = &m.sub;
    }
    g.set_columns(columns ? column + 1 : 1);
    g.set_rows(rows);
    if (subItems)
        for (const MenuItem& m : *subItems)
            sub.push_back(Entry(m));
    g_picked = std::move(picked);
    g.set_items(std::make_shared<slint::VectorModel<MenuEntry>>(main));
    g.set_sub_items(std::make_shared<slint::VectorModel<MenuEntry>>(sub));
    g.set_width(Width(items));
    g.set_sub_width(subItems ? Width(*subItems) : 150.0f);
    g.set_x(x);
    g.set_y(y);
    g.set_visible(true);
    TheApp().dirty = true;
}

void PopupMenu(generated::MenuId menu, int index, float x, float y, std::function<void(int)> picked)
{
    const auto top = generated::Menu(menu);
    if (index < 0 || size_t(index) >= top.size())
        return;
    const generated::MenuNode& popup = top[size_t(index)];
    PopupMenu(MenuItems({popup.children, popup.count}), x, y, std::move(picked));
}

} // namespace ui
