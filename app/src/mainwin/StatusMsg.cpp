#include "mainwin/StatusMsg.h"

#include "App.h"

#include <chrono>
#include <vector>

namespace mainwin::StatusMsg {

namespace {

// [0] is the application's own (g_app+1564).
std::vector<std::string>& Stack()
{
    static std::vector<std::string> s{std::string()};
    return s;
}
bool g_timedActive = false;    // g_statusTimedActive 0xDC8BBC
std::string g_timedText;       // g_statusTimedText

slint::Timer& Timer1()
{
    static slint::Timer t;
    return t;
}

void KillTimer1()
{
    Timer1().stop();
}

} // namespace

// 0x4B4360
void Push(const std::string& text)
{
    Stack().push_back(text);
    SetStatus(text);
    if (g_timedActive) {
        g_timedActive = false;
        KillTimer1();
    }
}

// 0x4B4420
void Pop()
{
    auto& s = Stack();
    if (s.size() <= 1)
        return;
    s.pop_back();
    if (s.size() == 1 && g_timedActive && !g_timedText.empty())
        SetStatus(g_timedText);
    else if (!s.back().empty())
        SetStatus(s.back());
}

// 0x4B4490
void SetText(const std::string& text)
{
    Stack().back() = text;
    if (!text.empty())
        SetStatus(text);
}

void SetBase(const std::string& text)
{
    Stack().front() = text;
    if (Stack().size() == 1 && !text.empty())
        SetStatus(text);
}

// 0x4B44E0
void ShowTimed(const std::string& text)
{
    if (g_timedActive)
        KillTimer1();
    g_timedActive = false;
    Timer1().start(slint::TimerMode::SingleShot, std::chrono::milliseconds(3000), [] { OnTimedExpire(); });
    g_timedActive = true;
    g_timedText = text;
    if (Stack().size() == 1)
        SetStatus(text);
}

// 0x4B4580
void OnTimedExpire()
{
    if (!g_timedActive)
        return;
    KillTimer1();
    g_timedActive = false;
    if (Stack().size() == 1 && !Stack().front().empty())
        SetStatus(Stack().front());
}

} // namespace mainwin::StatusMsg
