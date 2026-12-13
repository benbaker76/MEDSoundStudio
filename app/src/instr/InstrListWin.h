// InstrListWin: MED's "Instrument List" window (window id 6, class
// OctaInstrListWClass, cmd_instrumentList 0x448930), here the
// instrument-list panel (app/ui/panels/instrument-list.slint): a report
// list of the 63 instruments. A click makes the row's instrument the
// current one; the rows follow the instruments through the messages libmed
// sends the list (InstrWindow::InstrumentList: 0x8100 select, 0x8101 one
// row). MED's list view had LVS_EDITLABELS, but the window did not handle
// LVN_ENDLABELEDIT, so an edited label was dropped: nothing is edited here.
#pragma once

namespace instr {

class InstrListWin {
public:
    // WindowList's window 6 (g_app+24004): the list when it is open.
    static InstrListWin* Instance();

    // 0x468AA0
    InstrListWin();
    // 0x4691C0 (scalar deleting destructor): Song+10384 and g_app+24004
    // cleared, MWindow's destructor.
    ~InstrListWin();
    InstrListWin(const InstrListWin&) = delete;
    InstrListWin& operator=(const InstrListWin&) = delete;

    // 0x4697D0: title string 637, the nine columns (strings 639, 504,
    // 638, 505..510), 63 rows, the current instrument selected.
    void Create();
    // 0x468B00: the list view fills the window (the Slint layout).
    void OnSize(float w, float h);
    // 0x468B40: NM_CLICK on a row: Song::setCurrentInstrument.
    void OnNotify(int row);
    // 0x469210: the row's nine columns: "%02lX", the name, the sample's
    // size in bytes, loop start and length (when the loop is on), the loop
    // (string 511 "->" or 512 "<->"), transpose, finetune, volume.
    void UpdateRow(unsigned instrIdx);
    // 0x469430
    void UpdateAllRows();
    // 0x469B10: 0x8100 selects row wParam, 0x8101 updates row wParam,
    // 0x8102 updates every row. (libmed passes the instrument in lParam.)
    int WndProc(unsigned msg, int instr);

private:
    void pushRows();
    void select(int row);
};

} // namespace instr
