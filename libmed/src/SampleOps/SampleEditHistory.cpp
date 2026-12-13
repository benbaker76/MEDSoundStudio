// The sample editor's undo / redo (SampleEdWin's history part).
#include "med/SampleEditHistory.h"

#include "med/Host.h"

namespace med {

// 0x497600 SampleEdWin::SampleEdWin (history part): the work sample is a new
// 16-bit Sample (0x463270), undoCount from g_cfgSampleUndoCount (0xDC8838).
SampleEditHistory::SampleEditHistory(int32_t undoCount)
    : undoCount_(undoCount)
{
    debugTrace("UndoCount set to %d", undoCount_);
}

// MED's SampleEdWin::debugDump also printed the instrument number, the
// instrument's and the sample's uniqueIds, which the window knows.
void SampleEditHistory::trace(const char* what) const
{
    debugTrace("%s: undos=%d, redos=%d\n", what, int(undo_.size()), int(redo_.size()));
}

// 0x4970F0 SampleEdWin::beginOperation
void SampleEditHistory::beginOperation(const Sample& current)
{
    if (opDepth_ == 0) {
        work_ = current;  // operator=: shares the data; work keeps its id and is16Bit
        trace("Operation starting...");
    }
    ++opDepth_;
}

// 0x497B30 SampleEdWin::endOperation
bool SampleEditHistory::endOperation(const Sample& current)
{
    if (opDepth_ <= 0)
        debugTrace("endOperation mismatch!\n");
    if (opDepth_-- != 1)
        return false;
    trace("Operation complete...");
    redo_.clear();  // deque::_Tidy 0x497440
    // Unsigned compare, as MED. MED's own endOperation popped even an empty
    // stack (undoCount 0, a debug-STL assert); firFilter's inlined copy
    // checked for empty, as here.
    if (undo_.size() >= std::size_t(uint32_t(undoCount_)) && !undo_.empty())
        undo_.pop_front();
    undo_.emplace_back(current);
    return true;
}

void SampleEditHistory::abortOperation()
{
    if (opDepth_ > 0)
        --opDepth_;
}

// 0x497BA0 SampleEdWin::doUndo
bool SampleEditHistory::undo(Sample& current)
{
    bool done = false;
    if (!undo_.empty()) {
        redo_.emplace_front(current);
        current = undo_.back();  // setOrCreateSample 0x496070: operator=
        undo_.pop_back();
        done = true;
    }
    trace("After undo");
    return done;
}

// 0x497C30 SampleEdWin::doRedo
bool SampleEditHistory::redo(Sample& current)
{
    bool done = false;
    if (!redo_.empty()) {
        undo_.emplace_back(current);
        current = redo_.front();
        redo_.pop_front();
        done = true;
    }
    trace("After redo");
    return done;
}

// 0x497720 / 0x497440: the deques' destructors.
void SampleEditHistory::clear()
{
    undo_.clear();
    redo_.clear();
}

} // namespace med
