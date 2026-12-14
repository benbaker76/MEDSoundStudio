// The commands that open one of MED's windows close it when it is open
// already (a port addition: MED brought the open window to the front), and
// say whether it is (the toolbar button shows pressed, the menu item
// checked). Registered after everything else: each wraps the handler its
// window's port registered.
#include "Commands.h"
#include "dialogs/Dialog.h"
#include "instr/HighlifeEditWindow.h"
#include "panels/Panels.h"
#include "ui/Startup.h"

#include <functional>

namespace mainwin {

namespace {

void Toggle(std::initializer_list<int> ids, std::function<bool()> isOpen, std::function<void()> close)
{
    for (int id : ids) {
        commands::Handler h = commands::Get(id);
        if (!h.run)
            continue;
        commands::Register(id, {[run = h.run, isOpen, close] {
                                    if (isOpen())
                                        close();
                                    else
                                        run();
                                },
                                h.enabled, isOpen});
    }
}

void DialogToggle(std::initializer_list<int> ids, int resourceId)
{
    Toggle(ids, [resourceId] { return ui::OpenDialog(resourceId) != nullptr; },
           [resourceId] {
               if (ui::Dialog* d = ui::OpenDialog(resourceId))
                   d->End(ui::IDCANCEL);
           });
}

void PanelToggle(std::initializer_list<int> ids, panels::Id p)
{
    Toggle(ids, [p] { return panels::Shown(p); }, [p] { panels::Show(p, false); });
}

} // namespace

MED_UI_STARTUP(90)
{
    // the main toolbar's window buttons and their menu items
    DialogToggle({40077, 40107}, 123);   // Block List
    DialogToggle({40086, 40108}, 118);   // Block Properties
    DialogToggle({40078, 40109}, 120);   // Playing Sequence
    DialogToggle({40111, 40110}, 122);   // Section Sequence
    DialogToggle({40080, 40105}, 114);   // Instrument Properties
    DialogToggle({40081}, 151);          // Songs (Song > Select...)
    DialogToggle({40050}, 117);          // Song Properties
    DialogToggle({40185}, 141);          // Song Tempo
    DialogToggle({40051}, 115);          // Module Annotation
    // the synth editor (embedded dialog 142): its own Exit closes it
    Toggle({40047, 40101}, [] { return ui::OpenDialog(142) != nullptr; }, [] { commands::Run(40201); });
    // the docked panels
    PanelToggle({40043, 40100}, panels::Id::SampleEditor);
    PanelToggle({40058, 40106}, panels::Id::InstrumentPool);
    PanelToggle({40045}, panels::Id::InstrumentList);
    PanelToggle({40112}, panels::Id::TrackProperties);
    PanelToggle({40046}, panels::Id::MidiMessages);
    Toggle({40310}, [] { return instr::HighlifeEditWindow::IsOpen(); }, [] { instr::HighlifeEditWindow::OnClose(); });
    commands::RefreshStates();
}

} // namespace mainwin
