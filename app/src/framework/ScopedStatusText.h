// ScopedStatusText (0x491F10 / 0x491F40): a text in the status bar (part 3)
// for as long as the object lives, e.g. "Rendering..." round a long
// operation. Here a push / pop on the host's status stack.
#pragma once

#include <string>

namespace framework {

class ScopedStatusText {
public:
    // 0x491F10: SB_SETTEXT part 3, UpdateWindow.
    explicit ScopedStatusText(const std::string& text);
    // 0x491F40: part 3 cleared.
    ~ScopedStatusText();
    ScopedStatusText(const ScopedStatusText&) = delete;
    ScopedStatusText& operator=(const ScopedStatusText&) = delete;
};

} // namespace framework
