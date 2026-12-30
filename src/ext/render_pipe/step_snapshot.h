// ============================================================================
// src/ext/render_pipe/step_snapshot.h -- STEP_SNAPSHOT: the snapshot taken only
// for the packet whose emit would hold THE FENCE of the next Frame's steps
// ============================================================================
// NOT RETAIL. ext.render_pipe (P13_OVERLAP's snapshot, docs/android/P13_OVERLAP.md;
// the measure is the [Stress::overlap] line).
//
// THE CASE. With the render thread up and the frame not held by a cap, a Frame that
// steps waits at THE FENCE for the packet the previous tail published (about 1 ms on
// the desktop stress town: 0.3 ms of it the emit's wait for the GPU, 0.7 ms its own
// work). Then the steps run with the render thread idle. A snapshot on THAT packet
// alone lets the steps start beside its emit; a snapshot on every packet (the overlap
// governor's rule, overlap_governor.h) costs one copy per frame -- at speed 50 about
// nine copies per step -- and loses. This rule asks for the copies only for the
// packet built when the next Frame is predicted to step.
//
// THE PREDICTION (Predict). MainLoop::Frame steps when its accumulator reaches one
// fixed step. At a pipelined tail the host reports how long until it does, counted
// from now (Host::StepDueUs: the step less the accumulator and the time since the
// Frame began). The next Frame begins when this tail returns, so the next Frame steps
// when that time is within the tail's own span: the main half, the hand-off's wait,
// the publish. The span is smoothed over the tails (TailSpan) and widened by a margin,
// since a miss only keeps today's fence while a false hit costs one copy.
//
// THE RULE (Step / Copy / Idle; one Step a Frame that stepped). Per step:
//   gain  what the steps and the emit run side by side: with copies, from the claim to the
//         emit's gate or the steps' end; without, the wait THE FENCE had, at most the
//         steps' own time (short steps cannot hide a longer emit);
//   cost  the main-thread time of the copies built since the last step (the hits' and
//         the false hits') that the hand-off behind them did not absorb: while the main
//         thread waits there for the render thread anyway, a copy only shortens that wait;
//   idle  the waits since the last step that something other than the work sets: the frame
//         cap's sleep, and a wait over kPacedUs for the display in BeginCommands or in
//         Present (vsync, an external limiter). A wait removed from a cycle held back
//         there only moves (more CPU, nothing gained), so only the gain beyond it counts.
// On while gain less idle beats cost by kMarginUs; a switch holds kHoldSteps steps. On
// at install: the first steps measure it.
// Engine-free (tests/unit/ext_render_pipe_test.cpp drives it).
// ============================================================================
#pragma once

#include <cstdint>

namespace Ext {
namespace RenderPipe {

class StepSnapshot {
public:
    // The margin the tail's span is widened by (a fraction and a floor).
    static constexpr double  kSpanSlack  = 0.25;
    static constexpr int64_t kSpanFloorUs = 200;
    // The gain must beat the cost by this much per step.
    static constexpr double  kMarginUs   = 100.0;
    // A wait at the emit's BeginCommands or in its tail up to this long is the GPU's own pace.
    static constexpr int64_t kPacedUs    = 500;
    // One second of steps at 60 Hz between switches.
    static constexpr int32_t kHoldSteps  = 60;
    // The smoothing weight of one sample.
    static constexpr double  kWeight     = 1.0 / 16.0;

    // ---- the prediction ------------------------------------------------------
    // One pipelined tail's span, entry to return (us).
    void TailSpan(int64_t us) {
        if (us < 0) return;
        _spanUs = _spans == 0 ? static_cast<double>(us)
                              : _spanUs + (static_cast<double>(us) - _spanUs) * kWeight;
        ++_spans;
    }

    // The next Frame steps: the fixed step is due within `dueUs` from now (<= 0: overdue).
    bool Predict(int64_t dueUs) const {
        if (dueUs <= 0) return true;
        if (_spans == 0) return false;
        const double slack = _spanUs * kSpanSlack;
        const double horizon = _spanUs + (slack > kSpanFloorUs ? slack : static_cast<double>(kSpanFloorUs));
        return static_cast<double>(dueUs) <= horizon;
    }

    // ---- the rule ------------------------------------------------------------
    // A copy built for a predicted packet (main thread time, us). `absorbed`: the hand-off after it
    // still waited for the render thread, so the copy only shortened that wait.
    void Copy(int64_t us, bool absorbed) {
        if (us <= 0) return;
        ++_cycleCopies;
        if (!absorbed) _cycleCopyUs += us;
    }

    // A wait of the main thread that something other than the frame's work set (us): the frame cap's
    // sleep, and the held-back part (HeldBack) of a wait at the emit's BeginCommands or in its tail.
    void Idle(int64_t us) {
        if (us > 0) _cycleIdleUs += us;
    }

    // The part of a wait inside BeginCommands or Present that says the display or a limiter holds
    // the frame back; a GPU a fraction of a millisecond behind does not.
    static int64_t HeldBack(int64_t us) { return us > kPacedUs ? us - kPacedUs : 0; }

    // A Frame stepped; `removableUs` is the fence wait the snapshot removes (see the banner).
    // True: the state switched.
    bool Step(int64_t removableUs) {
        const double gain = static_cast<double>(removableUs > 0 ? removableUs : 0);
        if (_steps == 0) {
            _gainUs = gain;
            _costUs = static_cast<double>(_cycleCopyUs);
            _idleUs = static_cast<double>(_cycleIdleUs);
        } else {
            _gainUs += (gain - _gainUs) * kWeight;
            // A cycle without a copy (the rule off, or a miss) says nothing of the cost.
            if (_cycleCopies > 0) _costUs += (static_cast<double>(_cycleCopyUs) - _costUs) * kWeight;
            _idleUs += (static_cast<double>(_cycleIdleUs) - _idleUs) * kWeight;
        }
        ++_steps;
        _cycleCopies = 0;
        _cycleCopyUs = 0;
        _cycleIdleUs = 0;
        if (_held < kHoldSteps) {
            ++_held;
            return false;
        }
        const bool want = NetGainUs() > _costUs + kMarginUs;
        if (want == _on) return false;
        _on   = want;
        _held = 0;
        return true;
    }

    bool    On() const { return _on; }
    int64_t SpanUs() const { return static_cast<int64_t>(_spanUs); }
    int64_t GainUs() const { return static_cast<int64_t>(_gainUs); }
    int64_t CostUs() const { return static_cast<int64_t>(_costUs); }
    int64_t IdleUs() const { return static_cast<int64_t>(_idleUs); }

private:
    // What the removed wait shortens the cycle by: the part the cap's sleep would not absorb.
    double NetGainUs() const { return _gainUs > _idleUs ? _gainUs - _idleUs : 0.0; }

    bool     _on          = true;   // on at install: the first steps measure it
    int32_t  _held        = 0;       // steps since install or the last switch
    uint64_t _steps       = 0;
    uint64_t _spans       = 0;
    double   _spanUs      = 0.0;     // smoothed tail span
    double   _gainUs      = 0.0;     // smoothed removable fence wait per step
    double   _costUs      = 0.0;     // smoothed copy time per step
    double   _idleUs      = 0.0;     // smoothed cap sleep per step
    int32_t  _cycleCopies = 0;       // since the last step
    int64_t  _cycleCopyUs = 0;
    int64_t  _cycleIdleUs = 0;
};

}  // namespace RenderPipe
}  // namespace Ext
