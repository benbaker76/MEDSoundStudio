// The sample editor's undo/redo, without the window.
//
// MED kept it in SampleEdWin: a work Sample (+120) every operation writes,
// std::deque<SampleRef> undo (+276, size +304) and redo (+308, size +336)
// stacks, the undo limit (+340, setting SampleUndoCount g_cfgSampleUndoCount
// 0xDC8838, default 5) and the operation nesting depth (+344). The offsets
// below are SampleEdWin's. Entries are Samples sharing their data
// (copy-on-write), so a step costs a reference until something writes.
//
// The window (ui.sampleed) owns the current sample (the instrument's, in the
// song): every call that MED made with SampleEdWin+116 takes it here, and
// committing a sample (SampleEdWin::setOrCreateSample 0x496070: assign, or
// create the instrument's sample from Config 1935..1937, then send 0x502)
// stays the window's job.
#pragma once

#include "med/Sample.h"

#include <cstdint>
#include <deque>

namespace med {

class SampleEditHistory {
public:
    // 0x497600 SampleEdWin::SampleEdWin (the history part): undoCount from
    // g_cfgSampleUndoCount; MED traced "UndoCount set to %d".
    explicit SampleEditHistory(int32_t undoCount = 5);

    int32_t undoCount() const { return undoCount_; }
    void setUndoCount(int32_t n) { undoCount_ = n; }
    int32_t depth() const { return opDepth_; }
    bool inOperation() const { return opDepth_ > 0; }

    // 0x494300 SampleEdWin::canUndo / 0x494320 canRedo (with "a sample is
    // present" checked by the caller).
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    std::size_t undoSize() const { return undo_.size(); }
    std::size_t redoSize() const { return redo_.size(); }

    // 0x4970F0 SampleEdWin::beginOperation: on the outermost call, the work
    // sample becomes a copy (shared data) of `current`; depth + 1. MED first
    // created the instrument's sample when there was none (the window's
    // setOrCreateSample) and traced "Operation starting...".
    void beginOperation(const Sample& current);

    // The sample the running operation writes (SampleEdWin+120).
    Sample& work() { return work_; }
    const Sample& work() const { return work_; }

    // 0x497B30 SampleEdWin::endOperation: depth - 1 ("endOperation
    // mismatch!" traced when it was not positive). On the outermost end:
    // the redo stack is cleared, the oldest undo step dropped when the
    // stack holds undoCount steps, `current` pushed as an undo step, and
    // true returned: the caller then commits work() as the current sample.
    // MED's own endOperation popped even an empty stack (undoCount 0); its
    // inlined copy in firFilter (0x4994F0) checks for empty: the port does.
    bool endOperation(const Sample& current);

    // Port-only: close an operation MED never opened (SampleOps returned
    // false). Depth - 1; nothing is recorded.
    void abortOperation();

    // 0x497BA0 SampleEdWin::doUndo: `current` pushed at the front of redo,
    // the newest undo step assigned to `current` (Sample::operator=, data
    // only, as setOrCreateSample did) and popped. False when the stack is
    // empty. Traces "After undo" either way. The window then sends 0x502.
    bool undo(Sample& current);

    // 0x497C30 SampleEdWin::doRedo: `current` pushed at the back of undo
    // (no undoCount trim, as MED), the front redo step assigned to it and
    // popped. Traces "After redo".
    bool redo(Sample& current);

    // Drop both stacks (MED's deque destructors, 0x497720 / 0x497440).
    void clear();

private:
    // deque<SampleRef>::push_front / push_back (0x497A20 / 0x497AB0) copy-
    // constructed the stored step: one new uniqueId from g_nextInstrumentId
    // (0xDC09C0) per push. The port emplaces (exactly one Sample copy).
    void trace(const char* what) const;

    Sample work_;                  // +120 (12-byte SampleRef)
    std::deque<Sample> undo_;      // +276 (map +292, map size +296, offset +300, size +304)
    std::deque<Sample> redo_;      // +308 (size +336)
    int32_t undoCount_ = 5;        // +340
    int32_t opDepth_ = 0;          // +344
};

} // namespace med
