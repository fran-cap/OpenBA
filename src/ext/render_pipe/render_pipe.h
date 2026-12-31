// ============================================================================
// src/ext/render_pipe/render_pipe.h -- ext.render_pipe (class A, default ON)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/RENDERPIPE0.md; THREADRESEARCH.md section 1.5.
//
// The frame's emit (Renderer::Draw pass 2, the post-scene draws, the post-draw
// callbacks, EndCommands, the frame index, Present) runs one frame behind the
// gather (GameUpdateLoop::Draw steps 1-6 and pass 1). RENDERPIPE-1 runs it on a
// render thread (docs/extensions/handins/RENDERPIPE1.md) when the machine has
// at least three physical cores (Cpu::RenderThread); otherwise RENDERPIPE-0's
// sequential split runs it on the main thread in the PIPELINED ORDER (pass 1 of
// frame N+1, then the held packet of frame N). The sim is unchanged: before any
// fixed step the packet is joined (MainLoop::_extFrame, kExtBeforeSteps).
//
// Selected through ONE engine seam, Engine::MainLoop::_extFrame (MainLoop.h),
// set by Sync() at boot and on every Extensions-dialog toggle. Switching off
// takes effect at the next Frame tail (drain, then the seam is removed).
// ============================================================================
#pragma once

#include <cstdint>

namespace Ext {
namespace RenderPipe {

// Install the seam when ext.render_pipe is on (the switch-off is the hook's own,
// at the next Frame tail). Called by Ext::InitFromSettings, Ext::SetAndRecord and ext.town_screenshot.
void Sync();
bool Installed();

// Main thread, inside the fixed steps, before a write the in-flight emit reads (review F-225,
// S-028): a class-A toggle's seams (SetAndRecord), the sun map's descriptors and the video
// settings (the Options apply). When the steps run beside an emit (P13_OVERLAP), that emit is
// joined first; otherwise, or when not installed, nothing happens.
void SettleBeforeStepWrite();

// Per CSV window, for the [Stress::pipe] line (src/diag/stress_harness.cpp).
struct Counters {
    uint64_t pipelined   = 0;   // frames whose first half ran pipelined (a packet was held)
    uint64_t sequential  = 0;   // frames run unpipelined while installed (the faithful tail)
    uint64_t emits       = 0;   // packets emitted
    uint64_t drainStep   = 0;   // emitted before a fixed step (the fence)
    uint64_t drainOther  = 0;   // emitted at a tail that then ran unpipelined
    uint64_t discarded   = 0;   // new packets dropped (device lost / BeginCommands failed in the emit)
    uint64_t idleWrites  = 0;   // frames that ran SunLight::Set / UpdateCamera (nothing pending)
    uint64_t idleSkips   = 0;   // frames that skipped them (fixes 4 and 5)
    // RENDERPIPE-1 (the render thread; all 0 in the sequential split)
    uint64_t waits       = 0;   // joins that blocked on the render thread (hand-off + fence)
    uint64_t waitsFence  = 0;   //   of which at the fence / a transition drain
    uint64_t waitUs      = 0;   // the time those joins blocked, us
    uint64_t latencyUs   = 0;   // sum over joined packets of hand-off -> Present done, us
    uint64_t latencyN    = 0;
    uint64_t recoveries  = 0;   // device-lost recoveries run on the main thread at a join
    // P13_OVERLAP (docs/android/P13_OVERLAP.md; render thread only)
    uint64_t overlapped  = 0;   // fences skipped: the steps ran beside a packet's emit (its snapshot)
    uint64_t snapshots   = 0;   // packets built with frozen copies
    uint64_t refused     = 0;   // packets the snapshot refused (they keep the fence)
    uint64_t snapshotUs  = 0;   // main-thread time building the copies, us
    uint64_t snapshotKB  = 0;   // arena bytes written, KB
    uint64_t snapshotCopies = 0;   // issue #253: geometries copied (summed over the snapshots)
    uint64_t snapshotItems  = 0;   //   draw items walked
    uint64_t snapshotReused = 0;   //   of which at a geometry already copied (no second copy)
    uint64_t snapshotKept   = 0;   //   of which at the live object (WorldGeometry modes)
    // The overlap governor at the window's end (overlap_governor.h): its state and smoothed measures
    bool     governorOn            = false;
    int64_t  governorRemovableUs   = 0;   // the fence wait a snapshot removes, per Frame
    int64_t  governorIdleUs        = 0;   // the main thread's other waits, per Frame
    int64_t  governorIdleWithoutUs = 0;   // on: what it would idle without the copies (off: = idle)
    // The resource pin (resource_pin.h, P13_OVERLAP 2.8): EdgeMesh frees while the render thread runs
    uint64_t pinChecks   = 0;   // ~EdgeMesh calls the seam saw
    uint64_t pinWaits    = 0;   //   of which freed a mesh the packet in flight still drew: waited
    uint64_t pinWaitUs   = 0;   //   their wait, us
    uint64_t pinMaxUs    = 0;   //   the longest
    uint64_t pinTimeouts = 0;   //   of which gave up at the bound (the free ran beside pass 2)
    // SMOOTHREPLAY (render_pipe_replay; the render thread's, read here)
    uint64_t replayClaims  = 0;   // emits that found their gate claimed with the display clock on
    uint64_t replayFrames  = 0;   // replayed frames presented
    uint64_t replayNoLayer = 0;   // claims with no usable interface record (a tool or the save-load screen drew)
    uint64_t replayStopped = 0;   // claims whose replays ended on a lost device or a refused begin
    uint64_t replayYielded = 0;   // claims whose replays ended because a step waited for the device lock
    uint64_t replayTool    = 0;   // real frames whose record carries an overlay (the tool's, ext.site_highlight's)
    int64_t  gpuFrameUs    = -1;  // the GPU's time for the last completed frame, us (-1: the backend does not measure it)
    int64_t  gpuFrameMaxUs = -1;  // the largest one a replayed frame was planned with this window (-1: none)
    // OVERLAP: the frame timeline on both threads (the [Stress::overlap] line; render thread only).
    // A Frame tail closes one period (tail to tail); it is a STEP period when the Frame stepped
    // (THE FENCE ran), else a PLAIN one. Sums in us over the window.
    uint64_t tlStepFrames   = 0;   // pipelined tails of Frames that stepped
    uint64_t tlPlainFrames  = 0;   // pipelined tails of Frames that did not
    uint64_t tlStepPeriodUs = 0;   // the periods ending at those tails
    uint64_t tlPlainPeriodUs = 0;
    uint64_t tlStepsUs      = 0;   // the steps: THE FENCE's end to the tail
    uint64_t tlFenceUs      = 0;   // THE FENCE's wait (the emit up to its release)
    uint64_t tlFenceBeginUs = 0;   //   of which the emit had not passed BeginCommands (the GPU's / display's pace)
    uint64_t tlClaimUs      = 0;   // claimed steps: the claim's wait before them
    uint64_t tlGateUs       = 0;   //   and the wait for the release after them (the fence, moved)
    uint64_t tlHalfStepUs   = 0;   // the main half on step / plain Frames
    uint64_t tlHalfPlainUs  = 0;
    uint64_t tlHandoffUs    = 0;   // THE HAND-OFF's wait for the render thread
    uint64_t tlHandoffBeginUs = 0; //   of which the emit had not passed BeginCommands
    uint64_t tlHandoffN     = 0;   //   hand-offs that waited
    uint64_t tlMainWakeUs   = 0;   // the render thread's Release / Done -> the main thread's wait returned
    uint64_t tlMainWakeN    = 0;
    uint64_t tlJobs         = 0;   // the render thread (handoff.h HandoffTimeline): jobs done
    uint64_t tlWakeUs       = 0;   //   Publish -> WaitJob returned
    uint64_t tlJobUs        = 0;   //   the emit's span
    uint64_t tlBeginUs      = 0;   //   of which until BeginCommands returned
    uint64_t tlTailUs       = 0;   //   of which Release -> Done
    uint64_t tlIdleUs       = 0;   //   Done -> the next job
    uint64_t tlGpuUs        = 0;   // the GPU's frame time (timestamps) read once per emit
    uint64_t tlGpuN         = 0;
    // STEP_SNAPSHOT (step_snapshot.h; render thread only): the copies for the packet before a step
    uint64_t stepPredicted  = 0;   // packets that took the copies for a predicted step
    uint64_t stepHits       = 0;   //   whose next Frame stepped with the copies in place (fence claimed)
    uint64_t stepRefused    = 0;   //   whose next Frame stepped but the snapshot had refused them
    uint64_t stepWasted     = 0;   //   whose next Frame did not step (a false hit)
    uint64_t stepMisses     = 0;   // fences held by a packet without copies (not predicted)
    uint64_t stepSwitches   = 0;   // the rule switched on / off
    bool     stepOn         = false;   // the rule at the window's end, and its smoothed measures (us)
    int64_t  stepSpanUs     = 0;   //   the tail's span the prediction uses
    int64_t  stepGainUs     = 0;   //   what the steps and the emit run (or could run) side by side
    int64_t  stepCostUs     = 0;   //   the copies' time per step that no hand-off wait absorbed
    int64_t  stepIdleUs     = 0;   //   the waits the cap, the display or a limiter set, per step
};

// True while the packet runs on the render thread (installed, >= 3 physical cores).
bool Threaded();
Counters TakeWindow();

}  // namespace RenderPipe
}  // namespace Ext
