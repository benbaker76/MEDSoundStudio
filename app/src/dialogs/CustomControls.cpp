#include "dialogs/CustomControls.h"

#include "dialogs/Dialog.h"

#include <map>

namespace ui {

namespace {

std::map<std::string, CustomFactory>& Registry()
{
    static std::map<std::string, CustomFactory> r;
    return r;
}

// A class without a port yet: its name in a box.
class Placeholder : public CustomControl {
public:
    void Paint(editor::Canvas& c) override
    {
        c.Fill(0, 0, c.Width(), c.Height(), 0x1A1C22);
        c.Frame(0, 0, c.Width(), c.Height(), 0x3A3F4B);
        const float em = 11;
        const std::string& n = ClassName();
        const float w = c.CellWidth(em) * float(n.size());
        c.Text(n, (c.Width() - w) / 2, (c.Height() - c.CellHeight(em)) / 2, 0x6C7280, em);
    }
};

} // namespace

void CustomControl::NotifyParent(int code)
{
    if (owner_)
        owner_->SendCommand(id_, code);
}

void RegisterCustomClass(const std::string& className, CustomFactory factory)
{
    Registry()[className] = std::move(factory);
}

std::unique_ptr<CustomControl> CreateCustomControl(const std::string& className)
{
    auto it = Registry().find(className);
    std::unique_ptr<CustomControl> c = it != Registry().end() ? it->second() : nullptr;
    if (!c)
        c = std::make_unique<Placeholder>();
    c->class_ = className;
    return c;
}

} // namespace ui
