// The Host libmed talks to (med/Host.h): a do-nothing default until the
// program installs its own, ScopedStatus, and debugTrace (0x409EB0).
#include "med/Host.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>

namespace med {

namespace {

Host g_defaultHost;
std::atomic<Host*> g_host{&g_defaultHost};

} // namespace

Host& host()
{
    return *g_host.load(std::memory_order_acquire);
}

void setHost(Host* h)
{
    g_host.store(h ? h : &g_defaultHost, std::memory_order_release);
}

// StatusMsg (0x4B4360 / 0x4B4420)
ScopedStatus::ScopedStatus(const std::string& text)
{
    host().pushStatus(text);
}

ScopedStatus::~ScopedStatus()
{
    host().popStatus();
}

// 0x409EB0: MED zero-filled a 512-byte buffer, vsnprintf'd into it (longer
// text is cut), then OutputDebugString and, when g_traceLogFile (0xD65AB0)
// was open, fputs.
void debugTrace(const char* fmt, ...)
{
    char buf[512] = {};
    va_list va;
    va_start(va, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, va);
    va_end(va);
    host().log(buf);
}

} // namespace med
