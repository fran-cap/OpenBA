// ============================================================================
// src/ext/render_pipe/pipe_driver.h -- RENDERPIPE-1: the frame orchestration
// (fence, drains, hand-off), sequential or on a render thread
// ============================================================================
// NOT RETAIL. ext.render_pipe (docs/extensions/handins/RENDERPIPE1.md).
//
// Engine-free: the engine's Host lives in render_pipe.cpp, the unit test's in
// tests/unit/ext_render_pipe_test.cpp (with a std::thread as the render thread).
//
// Two modes, one state machine (pipe_state.h, depth 1):
//   SEQUENTIAL (no Handoff; RENDERPIPE-0, and every machine with fewer than
//     three physical cores): "join" = emit the held packet on the main thread,
//     in the pipelined order (pass 1 of N+1, then the packet of N).
//   THREADED (a Handoff and a render thread running WorkerLoop): the packet is
//     PUBLISHED at the Frame tail that held it and the render thread emits it
//     while the main thread goes on (the next Frame's prelude, and the main half
//     of N+1 when that Frame does not step). "join" = wait until the render
//     thread is idle, then read its result.
//
// Every join site (THE FENCE before a step, the drain of every transition,
// the hand-off at a pipelined tail) is followed by main-thread code that may
// write what the emit reads; the join is the acquire that orders them
// (handoff.h). Device lost in the threaded mode: the render thread only
// PRESENTS and reports the failure (EmitResult::recover); the recovery runs
// here, on the main thread, at the join (Host::Recover), where retail runs it
// (inside MainLoop::Draw, on the main thread, with nothing else in flight).
//
// RENDERPIPE_FENCE (docs/extensions/handins/RENDERPIPE_FENCE.md): THE FENCE,
// threaded, waits only until the emit RELEASED itself (packet.h: after the
// post-draw callbacks); the emit's tail (EndCommands, _frameUpdateTime, the frame
// index, Present) may still run while the steps do. That tail is SETTLED (waited
// idle, its result read, a lost device recovered) at the next Frame tail before
// anything that needs the render thread idle: a drain / faithful frame, or, in a
// pipelined frame, after the main half and before the publish (the main half
// overlaps the tail too; it never reads the context's frame index while a tail
// may run -- fix 2 takes it from the held packet). A tail that lost the device
// discards the packet gathered meanwhile, as the hand-off does.
//
// P13_OVERLAP (docs/android/P13_OVERLAP.md): a packet whose items point at frozen
// copies (Packet::overlap, snapshot.h) is not waited for at THE FENCE when its
// emit has not reached its Gate (packet.h): the fence claims the gate instead
// (Handoff::ClaimSteps), the emit runs on beside the steps and parks there. THE
// FENCE then moves to the Frame tail: the main thread opens the gate and waits
// for the release there, before the main half -- so the main half runs with
// nothing pending exactly as after a fence before the steps (fixes 4 and 5: the
// sun and the camera are written; the emit's tail may still run). Handoff::WaitIdle
// opens the gate too. An emit already past its gate is fenced as before. Before MainLoop::Update ends the loop
// (kExtBeforeTransition) the render thread is joined, so no step frees what the
// emit still reads; so it is before the pump dispatches a WM_ACTIVATE (kExtBeforeActivate),
// whose handlers rebuild the swap chain and reset the context the emit uses.
//
// The snapshot is taken only when it pays (overlap_governor.h, P13_OVERLAP section
// 10): every Frame tail feeds the governor the fence wait the snapshot removes (the
// wait THE FENCE had, or after claimed steps the emit's run beside them) and the main
// thread's other waits (the hand-off's, and the frame cap's sleep that Host::FrameCap
// reports); the next main half is asked for copies only while it is
// on (Packet::snapshot). The pose seam is installed per packet, with the render thread
// idle just before the publish (Host::BeforePublish): set while a packet with copies is
// in flight, null otherwise (the lookups cost what retail's do).
//
// THE WAIT THAT PACES THE FRAME comes last in a threaded Frame, after the publish: while a limiter,
// the display or the GPU holds the emit, the main thread waits for it there, until a lead before
// that present is due (early_wait.h; Host::Rest), so the next Frame reads the clock and the input
// when the wait is over and the picture does not age by it. An unpaced frame keeps the overlap: it
// waits at THE HAND-OFF. A packet with copies is never waited for here: the steps are meant to run
// beside it. While the gate is open only the governor and the replayed frames ask for such copies:
// STEP_SNAPSHOT does not, because a pace that holds each emit for milliseconds leaves its overlap
// nothing to shorten, and its copies would skip this wait once a step.
//
// THE FRAME CAP, threaded, sleeps in two parts: at the end of the Frame up to the lead the next one's
// work needs (Host::FrameRest; the emit runs meanwhile), so that one too samples late; and the rest
// between the main half and the publish (Host::FrameCap), so the presents keep the cap's spacing.
// ============================================================================
#pragma once

#include <chrono>
#include <cstdint>

#include "ext/render_pipe/early_wait.h"
#include "ext/render_pipe/handoff.h"
#include "ext/render_pipe/overlap_governor.h"
#include "ext/render_pipe/packet.h"
#include "ext/render_pipe/pipe_state.h"
#include "ext/render_pipe/render_pipe.h"   // Counters
#include "ext/render_pipe/step_snapshot.h"   // STEP_SNAPSHOT: the copies for the packet before a step

namespace Ext {
namespace RenderPipe {

// What one emit reports to the join.
struct EmitResult {
    bool    failed    = false;   // BeginCommands failed (retail's DrawFailed path ran in the emit)
    bool    lost      = false;   // the device was lost in Finish
    bool    recover   = false;   // threaded: the recovery half is still to run, on the main thread
    int32_t hr        = 0;       // the Present / removed-reason result the recovery reports
    int64_t presentUs = 0;       // NowUs() after Finish (the packet latency)
};

// SMOOTHREPLAY: the shortest steps worth a replayed frame, us (one costs about 2.5 ms and up:
// a present, a begin and pass 2).
constexpr int64_t kReplayStepUs = 4000;

inline int64_t NowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The driver's time source. A unit test passes its own, so that the length of a step is what the
// test says and not what a sleep happened to take.
struct SteadyClock {
    static int64_t NowUs() { return RenderPipe::NowUs(); }
};

// STEP_SNAPSHOT (step_snapshot.h): the governor's copies cost one per frame; with it off, the
// packet built when the next Frame is predicted to step takes the copies alone, so THE FENCE of
// that Frame's steps is claimed instead of waited (P13_OVERLAP's path, unchanged). The rule
// switches itself off where the removed wait does not pay for the copies.
//
// Host (main thread unless stated):
//   int64_t    StepDueUs();                       us from now until MainLoop's accumulator reaches one step
//   int32_t    ContextFrameIndex();               Context::_frameIndex (only read when nothing is in flight)
//   void       MainHalf(Packet& next, const TailPlan& plan);   steps 1-6 + pass 1 into next.slot
//   EmitResult Emit(const Packet& p, Handoff* h);              the EMITTING thread: render (h non-null:
//                                                              threaded, the emit calls h->Release()) or main
//   void       Recover(const EmitResult& r);                   the device-lost recovery half (threaded only)
//   void       AfterJoin(const Packet& next);                  render idle, a skipping frame kept: the camera shadow
//   void       BeforePublish(const Packet& next);              threaded, render idle: the packet goes next
//   void       OverlapSwitch(const OverlapGovernor& g);        the governor switched
//   int64_t    FrameCap();                                     threaded: the frame cap, before the publish; its
//                                                              wait, us (sequential: the main half's own start)
//   int64_t    FrameRest(int64_t leadUs);                      threaded: the end of a pipelined Frame: sleep until
//                                                              `leadUs` before the cap's next deadline; the time, us
//   int64_t    Rest(int64_t us);                               threaded: sleep `us`, finely; the time slept, us
//   void       FaithfulTail();                                 MainLoop::Frame's own two tail statements
// Clock: NowUs() is read by the main thread and, for EmitResult::presentUs, by the render thread.
template <class Host, class Clock = SteadyClock>
class Driver {
public:
    // Threaded when `h` is non-null (its render thread runs WorkerLoop).
    void Attach(Handoff* h) { _handoff = h; }
    bool Threaded() const { return _handoff != nullptr; }
    const PipeState& State() const { return _state; }

    void Reset() {
        _state     = PipeState{};
        _held      = Packet{};
        _result    = EmitResult{};
        _publishUs = 0;
        _tail      = false;
        _overlapping = false;
        _governor  = OverlapGovernor{};
        _early     = EarlyWait{};
        _capLead   = CapLead{};
        _beforeUs  = 0;
        _workUs    = 0;
        _claimUs   = 0;
        _removableUs = 0;
        _idleUs    = 0;
        _stepped   = false;
        _stepsUs   = 0;
        _stepSpanUs = 0;
        _replay    = false;
        _replaySnapshot = false;
        _tlTailUs  = 0;
        _tlPeriodUs = 0;
        _tlStepped = false;
        _step      = StepSnapshot{};
        _heldPredicted = false;
        _besideUs  = 0;
        _handoffWaited = false;
    }

    Counters TakeWindow() {
        Counters c = _counters;
        _counters = Counters{};
        if (_handoff != nullptr) {   // OVERLAP: the render thread's side of the timeline
            const HandoffTimeline t = _handoff->TakeTimeline();
            c.tlJobs    = t.jobs;
            c.tlWakeUs  = t.wakeUs;
            c.tlJobUs   = t.jobUs;
            c.tlBeginUs = t.beginUs;
            c.tlTailUs  = t.tailUs;
            c.tlIdleUs  = t.idleUs;
        }
        c.governorOn            = _governor.On();
        c.governorRemovableUs   = _governor.RemovableUs();
        c.governorIdleUs        = _governor.IdleUs();
        c.governorIdleWithoutUs = _governor.IdleWithout();
        c.stepOn     = _step.On();   // STEP_SNAPSHOT
        c.stepSpanUs = _step.SpanUs();
        c.stepGainUs = _step.GainUs();
        c.stepCostUs = _step.CostUs();
        c.stepIdleUs = _step.IdleUs();
        return c;
    }

    // kExtBeforeSteps: THE FENCE. The sim never runs with a packet in flight
    // up to its post-draw callbacks (threaded: its tail may still run) --
    // P13_OVERLAP: except one whose emit reads frozen copies, parked at its gate.
    void BeforeSteps(Host& host) {
        Fence(host);
        _stepsUs = NowUs();   // SMOOTHREPLAY: the steps start here (the fence's wait is not theirs)
    }

    // True between a fence that let the steps overlap an emit's tail and the
    // settle of that tail (the unit test reads it).
    bool TailInFlight() const { return _tail; }

    // True while the steps run beside an emit that has not reached its gate (the unit test reads it).
    bool Overlapping() const { return _overlapping; }

    // SMOOTHREPLAY: the next main half is asked for the copies whatever the governor says (the unit
    // test reads it).
    bool ReplaySnapshot() const { return _replaySnapshot; }

private:
    // Every time read in this class goes through the Clock (hides the free NowUs).
    static int64_t NowUs() { return Clock::NowUs(); }

    void Fence(Host& host) {
        _stepped = true;
        if (_state.DrainBeforeSteps(true)) {
            // STEP_SNAPSHOT: the packet this fence holds was predicted (and got its copies, or
            // the snapshot refused it), or it was not (a miss: the fence as before).
            if (_handoff != nullptr) {
                if (_heldPredicted && _held.overlap)
                    ++_counters.stepHits;
                else if (_heldPredicted)
                    ++_counters.stepRefused;
                else if (!_held.overlap)
                    ++_counters.stepMisses;
            }
            _heldPredicted = false;
            // P13_OVERLAP: a packet with a snapshot runs on during the steps, up to its gate --
            // from its BeginCommands on (review F-158), or from that begin's wait for the GPU where
            // the backend says it (Handoff::NoteBeginWaits): the claim's wait for it is the GPU's /
            // display's pace, idle as the fence's is (FenceForGovernor).
            if (_handoff != nullptr && _held.overlap) {
                const int64_t askedUs = NowUs();
                const bool claimed = _handoff->ClaimSteps();
                const int64_t claimUs = NowUs();
                _idleUs += Span(askedUs, claimUs);
                _step.Idle(StepSnapshot::HeldBack(Span(askedUs, claimUs)));   // STEP_SNAPSHOT
                _counters.tlClaimUs += static_cast<uint64_t>(Span(askedUs, claimUs));   // OVERLAP
                if (claimed) {
                    _overlapping = true;
                    _claimUs = claimUs;
                    ++_counters.overlapped;
                    return;
                }
            }
            ++_counters.drainStep;
            if (_handoff != nullptr)
                FenceForGovernor(host);
            else
                Join(host, false);
        }
    }

public:
    // kExtBeforeTransition (P13_OVERLAP): MainLoop::Update is about to shut down and
    // delete the current loop. Nothing of the emit may be in flight then: the render
    // thread is joined here (its gate opened by the wait). The Frame's tail then sees
    // the new loop and runs unpipelined.
    void BeforeTransition(Host& host) {
        if (_handoff == nullptr) return;
        _overlapping = false;
        SettleTail(host, false);
        if (_state.Pending()) {
            ++_counters.drainOther;
            Join(host, false);
        }
    }

    // A step is about to write what the overlapped emit's pass 2 reads (review F-225, S-028: a
    // class-A toggle's seam pointers, the sun map's descriptors): join the emit first, as a loop
    // transition does. Nothing to do when the steps do not run beside an emit (the fence waited).
    void SettleOverlap(Host& host) {
        if (!_overlapping) return;
        BeforeTransition(host);
    }

    // kExtBeforeActivate (review S-002 / S-010): the pump inside the steps is about to dispatch a
    // WM_ACTIVATE. Its handlers write what the emit uses with no lock: the FSE refocus
    // Context::Reset (src/app/main.cpp) and DeviceData_OnActivate's swap-chain Resize (ClearState,
    // the colour buffer's release, ResizeBuffers). An overlapped emit (P13_OVERLAP) or a fenced
    // tail may be running beside the steps: join the render thread first, as a transition does.
    void BeforeActivate(Host& host) { BeforeTransition(host); }

    // kExtFrameTail. True: the extension was switched off -- uninstall now (the
    // render thread is idle and joined).
    bool Tail(Host& host, const TailInputs& in) {
        // OVERLAP: this tail closes one period of the timeline (counted when it pipelines).
        const int64_t tailUs = NowUs();
        _tlStepped = _stepped;
        _tlPeriodUs = _tlTailUs != 0 ? tailUs - _tlTailUs : 0;
        _tlTailUs = tailUs;
        // SMOOTHREPLAY: replayed frames need a packet with copies in flight when a long step starts,
        // and the governor turns the copies off where they do not shorten the frame (a GPU-bound
        // town). So while the row's replay is asked for and the last steps ran at least
        // kReplayStepUs, every main half takes them.
        if (_stepped) _stepSpanUs = NowUs() - _stepsUs;
        _replay = in.replay && _handoff != nullptr;
        _replaySnapshot = _replay && _stepSpanUs >= kReplayStepUs;
        // P13_OVERLAP: the steps are over; the emit parked at its gate goes on, and THE FENCE
        // the steps skipped is waited for here.
        if (_overlapping) {
            _overlapping = false;
            const int64_t parkedUs = _handoff->OpenGate();
            const int64_t openUs   = NowUs();
            // The wait THE FENCE would have had before the steps less the part still waited
            // here: the emit's run from the claim to its gate (the whole steps when it had
            // not reached it), less its wait for the GPU / display at BeginCommands in that
            // span (a snapshot only moves that wait).
            const int64_t besideEnd = parkedUs != 0 ? parkedUs : openUs;
            const int64_t besideUs  = besideEnd - _claimUs;
            const int64_t blockedUs = Span(_claimUs, Earlier(_handoff->BegunUs(), besideEnd));
            _removableUs += besideUs > blockedUs ? besideUs - blockedUs : 0;
            // The fence moved here: its wait for an emit still short of BeginCommands is idle too
            // (at 1x the emit waits there for the display; the steps take less than that).
            const int64_t waitUs = FenceReleased(host);
            const int64_t lateUs = Span(openUs, Earlier(_handoff->BegunUs(), openUs + waitUs));
            _idleUs += lateUs;
            _besideUs = besideUs;   // STEP_SNAPSHOT
            _step.Idle(StepSnapshot::HeldBack(blockedUs + lateUs));
            _counters.tlGateUs += static_cast<uint64_t>(waitUs);   // OVERLAP
        }
        if (_handoff != nullptr && _governor.Frame(_stepped ? _removableUs : 0, _idleUs))
            host.OverlapSwitch(_governor);
        // STEP_SNAPSHOT: one step's measure; a predicted packet whose Frame did not step was a
        // false hit (its copies bought nothing).
        const int64_t gainUs = _besideUs < _stepSpanUs ? _besideUs : _stepSpanUs;
        if (_handoff != nullptr && _stepped && _step.Step(gainUs)) ++_counters.stepSwitches;
        _besideUs = 0;
        if (!_stepped && _heldPredicted) ++_counters.stepWasted;
        _heldPredicted = false;
        _removableUs = 0;
        _idleUs      = 0;
        _stepped     = false;
        const TailPlan plan = _state.PlanTail(in);
        if (!plan.pipelined) SettleTail(host, false);   // the faithful tail needs the render thread idle
        if (plan.drain) {
            ++_counters.drainOther;
            Join(host, false);
        }
        if (!plan.pipelined) {
            ++_counters.sequential;
            host.FaithfulTail();
            _state.FaithfulFrame();
            return plan.uninstall;
        }
        Pipelined(host, plan);
        if (_handoff != nullptr) {
            NoteCap(host.FrameRest(_capLead.Us()));   // the last thing the Frame does
            _step.TailSpan(NowUs() - tailUs);         // STEP_SNAPSHOT: the next Frame starts now
        }
        return false;
    }

    // The render thread's body: park, emit, report, until Stop.
    void WorkerLoop(Host& host) {
        while (_handoff->WaitJob()) {
            _result = host.Emit(_held, _handoff);
            _result.presentUs = NowUs();
            _handoff->Done();
        }
    }

private:
    // Join the pending packet: emit it here (sequential) or wait for the
    // render thread (threaded). False: the frame gathered since must not be
    // emitted (the device was lost, or BeginCommands failed).
    bool Join(Host& host, bool handoff) {
        EmitResult res;
        if (_handoff != nullptr) {
            WaitIdle(handoff);   // ACQUIRE: the emit's writes are visible
            res = Collect();
        } else {
            res = host.Emit(_held, nullptr);
        }
        _state.Drained();
        ++_counters.emits;
        Recover(host, res);
        return !res.failed && !res.lost;
    }

    // Threaded: block until the render thread is idle, counted (a hand-off's wait is idle
    // time for the governor).
    void WaitIdle(bool handoff) {
        const int64_t t0 = NowUs();
        const bool waited = _handoff->WaitIdle();
        if (waited) {
            const int64_t t1 = NowUs();
            const int64_t us = t1 - t0;
            ++_counters.waits;
            if (!handoff) ++_counters.waitsFence;
            if (handoff) _idleUs += us;
            _counters.waitUs += static_cast<uint64_t>(us);
            // OVERLAP: the hand-off's wait, the part the emit spent before BeginCommands returned,
            // and the main thread's wake latency after the render thread's Done.
            if (handoff) {
                const int64_t beginUs = Span(t0, Earlier(_handoff->BegunUs(), t1));
                _counters.tlHandoffUs += static_cast<uint64_t>(us);
                _counters.tlHandoffBeginUs += static_cast<uint64_t>(beginUs);
                ++_counters.tlHandoffN;
                // STEP_SNAPSHOT: the display's or a limiter's hold, in BeginCommands or in Present.
                const int64_t releasedUs = _handoff->ReleasedUs();
                _handoffWaited = true;
                _step.Idle(StepSnapshot::HeldBack(beginUs));
                _step.Idle(StepSnapshot::HeldBack(Span(releasedUs > t0 ? releasedUs : t0, t1)));
            }
            NoteMainWake(t0, _handoff->DoneUs(), t1);
        }
    }

    // Threaded, the render thread idle: the joined emit's result, its latency and what the early
    // wait measures (early_wait.h; the paced part: BeginCommands, and the tail with Present).
    EmitResult Collect() {
        const EmitResult res = _result;
        const int64_t begunUs = _handoff->BegunUs();
        const int64_t doneUs  = _handoff->DoneUs();
        if (_beforeUs != 0) {
            const int64_t pacedUs =
                begunUs == 0 ? 0 : Span(_publishUs, begunUs) + Span(_handoff->ReleasedUs(), doneUs);
            _early.Emit(pacedUs, _publishUs - _beforeUs, _workUs, doneUs - _beforeUs);
        }
        if (res.presentUs >= _publishUs) {
            _counters.latencyUs += static_cast<uint64_t>(res.presentUs - _publishUs);
            ++_counters.latencyN;
        }
        return res;
    }

    void Recover(Host& host, const EmitResult& res) {
        if (res.recover) {
            ++_counters.recoveries;
            host.Recover(res);   // the MAIN thread, the render thread idle
        }
    }

    // THE FENCE before the steps, split for the governor: the part of its wait the emit spent
    // before its BeginCommands returned (the GPU's / display's pace) is idle, the rest (its
    // own work) is what a snapshot would remove.
    void FenceForGovernor(Host& host) {
        const int64_t t0 = NowUs();
        const int64_t waitUs = FenceReleased(host);
        if (waitUs == 0) return;
        const int64_t t1 = t0 + waitUs;
        const int64_t blockedUs = Span(t0, Earlier(_handoff->BegunUs(), t1));
        _removableUs += waitUs - blockedUs;
        _idleUs += blockedUs;
        _besideUs = waitUs;   // STEP_SNAPSHOT: what the steps could have run beside (Tail caps it at their span)
        _step.Idle(StepSnapshot::HeldBack(blockedUs));
        _counters.tlFenceUs += static_cast<uint64_t>(waitUs);        // OVERLAP
        _counters.tlFenceBeginUs += static_cast<uint64_t>(blockedUs);
    }

    // `until` when the job had not begun yet (0), else the earlier of the two.
    static int64_t Earlier(int64_t begun, int64_t until) {
        return begun == 0 || begun > until ? until : begun;
    }
    static int64_t Span(int64_t from, int64_t to) { return to > from ? to - from : 0; }

    // THE FENCE, threaded: wait until the pending emit released itself. When
    // its tail is done already (or it never released: a failed BeginCommands,
    // released by Done with busy cleared first) this is the full join; else
    // the tail is left in flight and settled at the next Frame tail. Returns
    // the time it waited, us.
    int64_t FenceReleased(Host& host) {
        const int64_t t0 = NowUs();
        const bool waited = _handoff->WaitReleased();   // ACQUIRE: the emit's writes up to PostDraw
        const int64_t t1 = NowUs();
        const int64_t waitUs = waited ? t1 - t0 : 0;
        if (waited) {
            NoteMainWake(t0, _handoff->ReleasedUs(), t1);   // OVERLAP (a job that never released: Done's)
            ++_counters.waits;
            ++_counters.waitsFence;
            _counters.waitUs += static_cast<uint64_t>(waitUs);
        }
        _state.Drained();
        ++_counters.emits;
        if (_handoff->Busy()) {
            _tail = true;
            return waitUs;
        }
        Recover(host, Collect());
        return waitUs;
    }

    // The tail a fence left in flight: wait idle, read its result, recover a
    // lost device. False: it lost the device (or failed) -- what was gathered
    // since must not be emitted.
    bool SettleTail(Host& host, bool handoff) {
        if (!_tail) return true;
        _tail = false;
        WaitIdle(handoff);
        const EmitResult res = Collect();
        Recover(host, res);
        return !res.failed && !res.lost;
    }

    // OVERLAP: one pipelined tail's period, steps and main half into the timeline.
    void NoteTimeline(int64_t halfUs) {
        const uint64_t half = halfUs > 0 ? static_cast<uint64_t>(halfUs) : 0;
        const uint64_t period = _tlPeriodUs > 0 ? static_cast<uint64_t>(_tlPeriodUs) : 0;
        if (_tlStepped) {
            ++_counters.tlStepFrames;
            _counters.tlStepPeriodUs += period;
            _counters.tlStepsUs += _stepSpanUs > 0 ? static_cast<uint64_t>(_stepSpanUs) : 0;
            _counters.tlHalfStepUs += half;
        } else {
            ++_counters.tlPlainFrames;
            _counters.tlPlainPeriodUs += period;
            _counters.tlHalfPlainUs += half;
        }
    }

    // OVERLAP: the main thread's wake latency after a wait that returned at `stampUs` (the render
    // thread's Release / Done; ignored when it is from before the wait began).
    void NoteMainWake(int64_t waitStartUs, int64_t stampUs, int64_t returnedUs) {
        if (stampUs < waitStartUs || returnedUs < stampUs) return;
        _counters.tlMainWakeUs += static_cast<uint64_t>(returnedUs - stampUs);
        ++_counters.tlMainWakeN;
    }

    void Pipelined(Host& host, const TailPlan& plan) {
        const bool pending = _state.Pending();
        Packet next;
        next.slot = plan.pass1Slot;
        // Fix 2: the index the context holds when this packet's pass 2 runs. With
        // a packet pending, or the tail of one a fence released still in flight,
        // that emit increments it first; the context is read only when nothing is
        // in flight (the render thread may be writing it). RENDERPIPE_FENCE: both
        // indices come from the held copy whenever a tail may run.
        const bool inFlight = pending || _tail;
        next.frameIndex = inFlight ? _held.frameIndex + 1 : host.ContextFrameIndex();
        next.modelIndex = inFlight ? _held.modelIndex + 1 : host.ContextFrameIndex();
        // STEP_SNAPSHOT: with the governor's copies off, this packet alone takes them when the
        // next Frame is predicted to step (its fence would wait for this emit). Not while the early
        // wait's gate is open: that wait comes first (the banner).
        const bool others   = _governor.On() || _replaySnapshot;
        const bool predicted = _handoff != nullptr && !others && !_early.On() && _step.On() &&
                               _step.Predict(host.StepDueUs());
        next.snapshot   = _handoff != nullptr && (others || predicted);
        next.replay     = _replay;

        const int64_t halfUs = NowUs();   // OVERLAP
        host.MainHalf(next, plan);   // threaded: concurrent with the emit of _held (or its tail)
        const int64_t halfSpanUs = NowUs() - halfUs;
        const int64_t workUs = halfSpanUs + (_tlStepped ? _stepSpanUs : 0);   // this Frame's, on this thread
        NoteTimeline(halfSpanUs);
        if (_handoff != nullptr) {
            _capLead.Frame(workUs);
            NoteCap(host.FrameCap());
        }
        if (next.overlap) _governor.Copy(next.copyUs);
        if (predicted) ++_counters.stepPredicted;   // STEP_SNAPSHOT
        ++_counters.pipelined;
        if (plan.renderIdle) ++_counters.idleWrites; else ++_counters.idleSkips;

        _handoffWaited = false;
        bool keep = SettleTail(host, true);     // a fenced tail: wait for it before N+1 goes
        if (pending) keep = Join(host, true);   // THE HAND-OFF: wait for N, then N+1 goes
        if (predicted) _step.Copy(next.copyUs, _handoffWaited);   // STEP_SNAPSHOT: a refused copy's cost too
        if (!keep) {
            _state.Discard(next.slot);
            ++_counters.discarded;
            return;
        }
        if (!plan.renderIdle) host.AfterJoin(next);
        _held = next;
        _heldPredicted = predicted;   // STEP_SNAPSHOT
        _state.Hold(next.slot);
        if (_handoff != nullptr) {
            host.BeforePublish(next);   // the render thread is idle (joined above, or nothing was pending)
            _beforeUs = _handoff->DoneUs();
            _workUs   = workUs;
            _publishUs = NowUs();
            _handoff->Publish();   // RELEASE: _held is written before
            if (_early.On() && !next.snapshot) WaitEarly(host);
        }
    }

    // The frame cap slept `us`: idle for the governor and for STEP_SNAPSHOT.
    void NoteCap(int64_t us) {
        _idleUs += us;
        _step.Idle(us);
    }

    // THE WAIT THAT PACES THE FRAME: the packet just published is held for the rest of the period.
    // With no lead this is the join, and a device the emit lost is recovered here: nothing was
    // gathered meanwhile. With one, the emit is left in flight for the next Frame's fence / hand-off.
    void WaitEarly(Host& host) {
        const int64_t leadUs = _early.LeadUs();
        if (leadUs == 0) {
            Join(host, true);
            return;
        }
        const int64_t restUs = _beforeUs + _early.PeriodUs() - leadUs - _publishUs;
        if (restUs <= 0) return;
        const int64_t sleptUs = host.Rest(restUs);
        _idleUs += sleptUs;
        _step.Idle(sleptUs);   // STEP_SNAPSHOT: the pace's wait, as the hand-off's was
        if (!_handoff->Busy()) _early.Waited(NowUs() - _handoff->DoneUs());
    }

    PipeState  _state;
    Packet     _held;              // the pending packet (the render thread reads it while busy)
    bool       _tail      = false; // RENDERPIPE_FENCE: a fence released the emit, its tail may run
    bool       _overlapping = false; // P13_OVERLAP: the steps run beside an emit short of its gate
    OverlapGovernor _governor;     // P13_OVERLAP: whether the next main half takes the copies
    EarlyWait  _early;             // whether and until when the Frame waits for its own emit before it ends
    CapLead    _capLead;           // how long before the frame cap's deadline the next Frame starts
    int64_t    _beforeUs  = 0;     // when the emit before the pending one was done (NowUs; 0: none)
    int64_t    _workUs    = 0;     // the pending packet's Frame: its steps and its main half, us
    int64_t    _claimUs   = 0;     // when the steps claimed the gate (NowUs)
    int64_t    _removableUs = 0;   // this Frame's fence wait the snapshot removes, us
    int64_t    _idleUs    = 0;     // the main thread's other waits since the last Frame tail, us
    bool       _stepped   = false; // this Frame reached THE FENCE (it steps)
    int64_t    _stepsUs   = 0;     // SMOOTHREPLAY: when this Frame's steps started (after the fence)
    int64_t    _stepSpanUs = 0;    // SMOOTHREPLAY: the last stepping Frame's steps, us
    bool       _replay    = false; // SMOOTHREPLAY: the replayed frames are asked for and a render thread is up
    bool       _replaySnapshot = false;   // SMOOTHREPLAY: the main half takes the copies for the replayed frames
    EmitResult _result;            // written by the emitting thread before Done
    Handoff*   _handoff   = nullptr;
    int64_t    _publishUs = 0;
    Counters   _counters;          // main thread only
    // OVERLAP: the timeline (main thread only)
    int64_t    _tlTailUs   = 0;    // the last Frame tail (NowUs; 0: none yet)
    int64_t    _tlPeriodUs = 0;    // this tail's period (0: the first)
    bool       _tlStepped  = false; // this tail's Frame stepped
    // STEP_SNAPSHOT (main thread only)
    StepSnapshot _step;
    bool       _heldPredicted = false;   // the held packet took its copies for a predicted step
    int64_t    _besideUs = 0;            // this Frame's steps ran (or could have) beside the emit, us
    bool       _handoffWaited = false;   // the last hand-off waited for the render thread
};

}  // namespace RenderPipe
}  // namespace Ext
