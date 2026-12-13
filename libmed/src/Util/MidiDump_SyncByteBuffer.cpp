// MED's SyncByteBuffer methods (0x436A10..0x4384E0, classified util) on
// MidiDump (med/Song.h). MED's buffer was {data, size, capacity} guarded by
// an event handle; here the vector holds the bytes and MidiDump::lock is the
// guard. MED's methods called each other with the guard held (resize ->
// reserve), so the work is done by the unlocked helpers below.
#include "med/Errors.h"
#include "med/Song.h"

#include <cstring>
#include <mutex>
#include <new>

namespace med {

namespace {

// 0x436A60 without the lock. MED realloc'd to exactly n when n exceeded the
// capacity (OM_Error_Nomem(n) on failure), then zero-filled the bytes from
// size to capacity: a vector grows with zeros, so only the allocation is left.
void reserveUnlocked(MidiDump& d, uint32_t n)
{
    if (n <= d.data.capacity())
        return;
    try {
        d.data.reserve(n);
    } catch (const std::bad_alloc&) {
        throwNomem(int(n));
    } catch (const std::length_error&) {
        throwNomem(int(n));
    }
}

// 0x436B40 without the lock.
void resizeUnlocked(MidiDump& d, uint32_t n)
{
    reserveUnlocked(d, n);
    d.data.resize(n);
}

} // namespace

// 0x4384E0: empty, then resize(initialSize). MED also cleared a byte at +12
// (the name buffer's first byte).
MidiDump::MidiDump(uint32_t initialSize)
{
    resizeUnlocked(*this, initialSize);
}

// 0x436A10: frees the buffer.
void MidiDump::clear()
{
    std::lock_guard<std::mutex> lk(lock);
    std::vector<uint8_t>().swap(data);
}

// 0x436A60
void MidiDump::reserve(uint32_t n)
{
    std::lock_guard<std::mutex> lk(lock);
    reserveUnlocked(*this, n);
}

// 0x436B40
void MidiDump::resize(uint32_t n)
{
    std::lock_guard<std::mutex> lk(lock);
    resizeUnlocked(*this, n);
}

// 0x436BB0: idx < size writes; idx == size appends; beyond, nothing.
void MidiDump::setByte(uint32_t idx, uint8_t v)
{
    std::lock_guard<std::mutex> lk(lock);
    if (idx < data.size()) {
        data[idx] = v;
        return;
    }
    if (idx == data.size()) {
        reserveUnlocked(*this, idx + 1);
        data.push_back(v);
    }
}

// 0x436C40: nothing for len 0.
void MidiDump::append(int len, const void* src)
{
    if (!len)
        return;
    std::lock_guard<std::mutex> lk(lock);
    size_t old = data.size();
    resizeUnlocked(*this, uint32_t(old + uint32_t(len)));
    std::memcpy(data.data() + old, src, size_t(uint32_t(len)));
}

// 0x436CD0: grows by count, moves [pos, size) up by count, zeroes [pos, pos + count).
void MidiDump::insertZeros(int pos, int count)
{
    std::lock_guard<std::mutex> lk(lock);
    uint32_t oldSize = uint32_t(data.size());
    uint32_t tail = oldSize - uint32_t(pos);
    resizeUnlocked(*this, uint32_t(count) + oldSize);
    if (tail)
        std::memmove(data.data() + pos + count, data.data() + pos, tail);
    std::memset(data.data() + pos, 0, size_t(uint32_t(count)));
}

} // namespace med
