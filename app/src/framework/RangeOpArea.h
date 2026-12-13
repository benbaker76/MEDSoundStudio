// RangeOpArea (RangeOpArea_wndProc 0x443C00): where a range operation
// works, as one or two drop-down combo boxes in the upper and lower half of
// the control: "All songs / Current song / Current block / Current track"
// (strings 531..534) and, unless the control's style has bit 0, "All
// instruments / Only current instrument" (529, 530). While a range is
// marked in the tracker the first box shows "Selection" (535) and is
// disabled. The transpose dialog (153: 1335).
//
// Messages: 0x500 selection mode (lParam != 0: "Selection"), 0x501 set
// (lParam: first box's index in the low byte, bit 31 the second box), 0x502
// get (*(uint32_t*)lParam, the same encoding; index 4 while "Selection").
// The control does not notify the dialog (its combo boxes' CBN_SELCHANGE
// stayed inside it).
#pragma once

#include "dialogs/CustomControls.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace framework {

class RangeOpArea : public ui::CustomControl {
public:
    static constexpr uint32_t SetSelectionModeMsg = 0x500, SetMsg = 0x501, GetMsg = 0x502;

    RangeOpArea();

    void SetSelectionMode(bool on);   // 0x500
    void Set(uint32_t value);         // 0x501
    uint32_t Get() const;             // 0x502

    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;
    void Created() override;          // WM_CREATE
    void Paint(editor::Canvas& c) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool KeyDown(const editor::Key& k) override;

protected:
    // FireRangeOpArea's strings differ.
    RangeOpArea(int firstText, int selectionText);

private:
    struct Combo {
        std::vector<std::string> items;
        int cur = -1;   // CB_GETCURSEL
    };
    bool hasSecond() const;
    void pick(int combo, int index);   // CB_SETCURSEL + CBN_SELCHANGE
    void drop(int combo);              // the list as a popup

    int firstText_;      // 531 / 679: four strings from here
    int selectionText_;  // 535 / 683
    Combo combo_[2];     // +0, +4 (the second only without style bit 0)
    int sel_ = 0;        // +8: the first box's choice, kept while "Selection"
    bool disabled_ = false;   // +12: "Selection" shown
    int focus_ = 0;      // which box has the keyboard
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace framework
