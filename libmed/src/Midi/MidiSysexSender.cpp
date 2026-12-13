// The sysex queue and its sender thread (0x474DB0..0x475D10).
#include "med/MidiOut.h"

#include "med/MidiSysexMsg.h"

namespace med {

// Without threads (the web build has no pthreads: std::thread throws)
// MED's sender thread's work is done inline when a slot is posted; Web
// MIDI's send does not block.
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
#define MED_SYSEX_INLINE 1
#endif

// 0x474E70
MidiSysexSender::MidiSysexSender()
{
#ifndef MED_SYSEX_INLINE
    thread_ = std::thread([this] { threadProc(); });
#endif
}

// MidiOut's destructor (0x476B20) posted WM_QUIT to the thread and waited
// for it; the messages already queued are sent first.
MidiSysexSender::~MidiSysexSender()
{
    {
        std::lock_guard<std::recursive_mutex> g(lock_);
        quit_ = true;
    }
    postedEvent_.notify_all();
    if (thread_.joinable())
        thread_.join();
}

// MidiSysexMsg::unprepareHeader (released the dump) or the free of an
// auto-delete buffer: the slot's copy goes.
void MidiSysexSender::releaseSlot(Slot& s)
{
    s.data.clear();
    s.data.shrink_to_fit();
    s.msg = nullptr;
    s.used = false;
}

// 0x474DB0
void MidiSysexSender::threadProc()
{
    while (sendNext(true)) {
    }
}

// One posted slot sent (the thread loop's body); false at WM_QUIT, or with
// `wait` false when nothing is posted.
bool MidiSysexSender::sendNext(bool wait)
{
    for (;;) {
        int idx = -1;
        IMidiOutPort* out = nullptr;
        std::vector<uint8_t> data;
        {
            std::unique_lock<std::recursive_mutex> g(lock_);
            if (wait)
                postedEvent_.wait(g, [this] { return quit_ || !posted_.empty(); });
            if (posted_.empty())
                return false;  // WM_QUIT
            idx = posted_.front();
            posted_.pop_front();
            Slot& s = slots_[size_t(idx)];
            if (!s.used)
                continue;
            out = s.out;
            data = s.data;
        }
        bool ok = out && out->sendLong(data.data(), data.size());
        if (ok) {
            // MOM_DONE (MidiOut::midiOutProc 0x475BA0)
            onDone(idx);
            return true;
        }
        // midiOutLongMsg failed: the slot is released at once.
        std::lock_guard<std::recursive_mutex> g(lock_);
        Slot& s = slots_[size_t(idx)];
        if (!s.autoDelete)
            --pendingCount_;
        releaseSlot(s);
        s.queued = false;
        // MED set no event here, so a waitAll already waiting for this slot
        // waited for the next MOM_DONE; the port wakes it.
        doneSignalled_ = true;
        doneEvent_.notify_all();
        return true;
    }
}

// 0x474ED0
int MidiSysexSender::addSlot(IMidiOutPort* out, const MidiDump& msg)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    for (int i = 0; i < NumSlots; ++i) {
        Slot& s = slots_[size_t(i)];
        if (s.used)
            continue;
        s.used = true;
        s.msg = &msg;
        s.out = out;
        s.queued = false;
        s.autoDelete = false;
        ++pendingCount_;
        s.data = midiSysexSnapshot(msg);  // MidiSysexMsg::prepareHeader
        return i + 1;
    }
    return 0;
}

// 0x474F40
void MidiSysexSender::send(int slotId)
{
    if (unsigned(slotId - 1) > 0x1F)
        return;
    {
        std::lock_guard<std::recursive_mutex> g(lock_);
        Slot& s = slots_[size_t(slotId - 1)];
        if (!s.used || s.queued)
            return;
        posted_.push_back(slotId - 1);  // PostThreadMessage(0x500)
        s.queued = true;
    }
    postedEvent_.notify_all();
#ifdef MED_SYSEX_INLINE
    while (sendNext(false)) {
    }
#endif
}

// 0x474FB0
void MidiSysexSender::onDone(int slotIndex)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    if (slotIndex < 0 || slotIndex >= NumSlots)
        return;
    Slot& s = slots_[size_t(slotIndex)];
    if (s.used) {
        if (!s.autoDelete)
            --pendingCount_;
        releaseSlot(s);
        s.queued = false;
    }
    doneSignalled_ = true;  // SetEvent
    doneEvent_.notify_all();
}

// 0x475040: an idle slot is released without --pendingCount (MED's).
bool MidiSysexSender::isBusy(int slot)
{
    std::lock_guard<std::recursive_mutex> g(lock_);
    if (slot < 0 || slot >= NumSlots)
        return false;
    Slot& s = slots_[size_t(slot)];
    if (s.used) {
        if (s.queued)
            return true;
        releaseSlot(s);
    }
    return false;
}

// 0x4750A0
bool MidiSysexSender::sendCopy(IMidiOutPort* out, const uint8_t* data, unsigned len)
{
    {
        std::lock_guard<std::recursive_mutex> g(lock_);
        int i = 0;
        while (slots_[size_t(i)].used) {
            if (++i >= NumSlots)
                return true;
        }
        Slot& s = slots_[size_t(i)];
        s.used = true;
        s.msg = nullptr;
        s.out = out;
        s.queued = false;
        s.autoDelete = true;
        s.data.assign(data, data + len);
        posted_.push_back(i);
        s.queued = true;
    }
    postedEvent_.notify_all();
    return false;
}

// 0x475D10
void MidiSysexSender::waitAll()
{
    for (;;) {
        bool busy = false;
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            for (Slot& s : slots_) {
                if (!s.used)
                    continue;
                if (s.queued)
                    busy = true;
                else
                    releaseSlot(s);
            }
        }
        if (!busy)
            break;
        // WaitForSingleObject on the auto-reset event.
        std::unique_lock<std::recursive_mutex> g(lock_);
        doneEvent_.wait(g, [this] { return doneSignalled_; });
        doneSignalled_ = false;
    }
}

} // namespace med
