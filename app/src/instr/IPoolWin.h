// IPoolWin: MED's "Instrument Pool" window (window id 4, class
// OctaInstrPoolWClass, cmd_instrumentPool 0x4486B0), here the
// instrument-pool panel (app/ui/panels/instrument-pool.slint). It shows the
// directories of the pool catalogue (med::InstrPool, g_app+23812), one at a
// time, and loads, stores, plays, renames and deletes their instrument
// files. Its WM_COMMAND ids (MENU 150, the context MENU 197, the toolbar)
// are registered as commands while it exists.
#pragma once

#include "main.h"   // generated from ui/main.slint (PoolRow)

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace med {
class IPoolEntry;
class IPoolDir;
} // namespace med

namespace instr {

class IPoolWin {
public:
    // WindowList::findById(4): the pool window when it is open.
    static IPoolWin* Instance();

    // 0x468050
    IPoolWin();
    // 0x468080 / 0x468BB0 (scalar deleting destructor): MWindow's.
    ~IPoolWin();
    IPoolWin(const IPoolWin&) = delete;
    IPoolWin& operator=(const IPoolWin&) = delete;

    // 0x469D10: the window's parts, the view style (config 2350), the
    // column titles, the config callbacks of 2350..2353, the folders.
    void Create();

    // 0x4683F0 (named for its toolbar button 0x6E): "Save Instrument Pool"
    // (string 514), then InstrPool::saveIndex. The registration check
    // (app_hasAltRegName, string 651) is dropped: saving is always allowed.
    void OnLoadInstrument();
    // 0x468090 (WM_SIZE: the toolbar autosized, the list view between it
    // and the status bar): the panel's Slint layout does it.
    // 0x468470: the window's close (vtable +104 with 1).
    void CallVfunc104();
    // 0x468490: config 2350 = 1, LVS_REPORT ("View Details", 40236).
    void SetViewIcon();
    // 0x4684E0: config 2350 = 0, LVS_LIST ("View List", 40235).
    void SetViewReport();
    // 0x468520: a folder chooser (string 502), then InstrPool::addDirectory.
    void OnChooseDir();
    // 0x468560..0x4685E0: config 2351 (the 8-bit sample file format) = n.
    static void SetSortMode0();
    static void SetSortMode1();
    static void SetSortMode2();
    static void SetSortMode3();
    static void SetSortMode4();
    // 0x468600..0x468660: config 2352 (the 16-bit sample file format) = n.
    static void SetFilter0();
    static void SetFilter1();
    static void SetFilter2();
    static void SetFilter3();
    // 0x468BE0: string 522 (folder n/m, its instruments, the total).
    void UpdateStatusText();
    // 0x468D70: with one item selected, its entry becomes +44; the entry
    // dialog's fields (g_ipoolHelpFields) are refreshed.
    void UpdateSelection();
    // 0x468E60 ("New List"): string 519, then every folder is dropped.
    void OnClearPool();
    // 0x468EF0 ("Open List", toolbar 0x6D): "Load Instrument Pool"
    // (string 513); with folders in memory, string 517 asks whether to
    // discard them (yes) or merge (no). Then InstrPool::loadIndex.
    void OnAddDirectory();
    // 0x469120: IPoolInstrPropDlg (dialog 148), modeless.
    void OnInstrProperties();
    // 0x469470: LVM_INSERTITEM with the entry's name, then its columns.
    void InsertItem(med::IPoolEntry* e, int index);
    // 0x4694E0: the current folder's entries.
    void FillList();
    // 0x469600: clamps (to count - 1), selects the folder in the combo box,
    // fills the list.
    void SelectDir(int dirIdx);
    // 0x469660 ("Remove Current Entry"): the selected entries leave the pool
    // (not the disk).
    void RemoveSelectedEntries();
    // 0x469BB0: the folders into the combo box, the current one kept.
    void FillDirCombo();
    // 0x46A0C0 ("Delete"): string 520, then the selected files are erased
    // and leave the pool.
    void DeleteSelectedFiles();
    // 0x46A230: an entry named string 521 in the current folder, its label
    // being edited.
    void AddNewEntry();
    // 0x46A340: PlaySoundA (SND_ASYNC | SND_FILENAME) for each selected
    // file: the port plays WAV files through SDL.
    void PlaySelected();
    // 0x46A450: the current folder's entries against the files on disk.
    void RescanDir();
    // 0x46A930: saves instruments first .. first + count - 1 (those with a
    // sample slot and a name) into the current folder and adds their
    // entries; the format from config 2351 / 2352, the extension
    // replaced when config 2353 is on.
    void StoreInstruments(unsigned first, unsigned count);
    // 0x46AD20
    void StoreCurrentInstrument();
    // 0x46AD40
    void StoreAllInstruments();
    // 0x46AD60 ("Delete Current Directory"): string 518 asks whether to
    // erase the folder on disk too.
    void RemoveDir();
    // 0x46B000: the window's WM_COMMAND ids.
    int OnCommand(int id, int code);
    // 0x46B670: 0x8100 / 0x8103 refill the folders, 0x8102 selects folder
    // lParam, 0x8104 updates entry wParam's columns lParam, 0x8105 renames
    // entry wParam to the text lParam.
    int OnUserMessage(uint32_t msg, uintptr_t wParam, intptr_t lParam);

    // loc_468FA0 (not a Hex-Rays function): loads the selected entries
    // into the song from the current instrument on.
    void LoadSelected();
    // loc_46A670 (not a Hex-Rays function): renames the entry's file
    // (MoveFile) and the list item; `entry` null: the item at `index`.
    void RenameEntry(med::IPoolEntry* entry, const std::string& name, int index = -1);
    // loc_4680F0 (not a Hex-Rays function): the item's columns in `mask`
    // (1 loop start, 2 loop length, 4 transpose, 8 finetune, 0x10
    // volume, 0x20 loop; -1 all).
    void UpdateItem(med::IPoolEntry* e, int index, unsigned mask);

    // +44: the selected entry (one item selected), or nullptr.
    med::IPoolEntry* SelectedEntry() const { return entry_; }

    // The list view's notifications (0x46B420 OnNotify): the panel's events.
    void OnRowClicked(int row, bool control, bool shift);
    void OnRowRightClicked(int row, float x, float y);   // NM_RCLICK: MENU 197
    void OnRowDoubleClicked(int row, bool shift, bool control, bool alt);   // NM_DBLCLK
    bool OnKeyDown(const std::string& key, bool control, bool shift);       // LVN_KEYDOWN
    void OnEndLabelEdit(int row, const std::string* text);                  // LVN_ENDLABELEDIT
    // The menu bar: MENU 150's popup `index` at x, y.
    void OnMenu(int index, float x, float y);

private:
    struct Row {
        std::vector<std::string> cells;
        bool selected = false;
    };
    med::IPoolDir* currentDir();
    // the list view's calls (LVM_*)
    void lvDeleteAllItems();
    void lvInsertItem(int index, const std::string& name);
    void lvSetItemText(int index, int column, const std::string& text);
    void lvDeleteItem(int index);
    int lvSelectedCount() const;
    bool lvSelected(int index) const;
    void lvSelectOnly(int index);
    void pushRows();
    void pushRow(int index);
    void pushView();

    int curDir_ = 0;                   // +40
    med::IPoolEntry* entry_ = nullptr; // +44
    std::vector<Row> rows_;            // the list view's items
    int focus_ = -1;                   // its focused item (LVIS_FOCUSED)
    int anchor_ = -1;                  // the shift-click anchor
    int editing_ = -1;                 // LVM_EDITLABEL
    bool redraw_ = true;               // WM_SETREDRAW
    std::shared_ptr<slint::VectorModel<PoolRow>> model_;
};

} // namespace instr
