#include "framework/ScopedStatusText.h"

#include <med/Host.h>

namespace framework {

// 0x491F10
ScopedStatusText::ScopedStatusText(const std::string& text)
{
    med::host().pushStatus(text);
}

// 0x491F40
ScopedStatusText::~ScopedStatusText()
{
    med::host().popStatus();
}

} // namespace framework
