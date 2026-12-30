// ============================================================================
// src/ext/render_pipe/early_wait.h -- how late a Frame may start while something
// outside the game paces the presents
// ============================================================================
// NOT RETAIL. ext.render_pipe (docs/extensions/handins/PACE_EARLYWAIT.md).
//
// A Frame samples the clock and the input at its start. When something outside the
// game paces the presents (a limiter or the display inside Present, a free swap-chain
// image in BeginCommands), the render thread holds a packet for the rest of the period
// and the main thread waits for it at the next hand-off: after the next Frame sampled,
// so that whole wait is age of the picture. Waiting before the Frame starts takes it out,
// but runs the two threads one after the other, and a Frame whose steps do not fit
// what the pace leaves would miss its present.
//
// So the wait ends a LEAD before the held present is due, and the lead is what the longest
// of the last Frames was short of, us:
//   slack  the pace's wait that would be left in the emit had its Frame started when the
//          present before it was done: the paced part of the emit (until BeginCommands
//          returned, and Release to Done), less what an earlier start gave it (the Frame's
//          steps and main half, less the publish's distance from that present);
//   lead   kMarginUs less the lowest slack, which rises again by 1/64 of the distance a
//          Frame. 0: the Frame starts when the present is done (Driver joins the emit).
// The lead moves by steps no longer than the work's own variation, where a choice between
// "wait" and "do not" jumps by a whole period each time it changes its mind.
//
// The gate: the pace holds the emit for 2 ms on average (an unpaced desktop emit waits
// 0.3 ms for the GPU), until it holds it for less than half the margin; each state is held
// for 120 Frames. A wait that outlasts the emit it waits for was not the pace's: the lead
// goes to the whole period at once, so a pace that went away costs one Frame, not a second.
// Engine-free (the unit test drives it).
// ============================================================================
#pragma once

#include <cstdint>

namespace Ext {
namespace RenderPipe {

class EarlyWait {
public:
    static constexpr double  kMarginUs   = 1000.0;       // the pace's wait the longest Frame keeps
    static constexpr double  kOnUs       = 2000.0;
    static constexpr double  kOffUs      = kMarginUs / 2.0;
    static constexpr int32_t kHoldFrames = 120;          // as the overlap governor's
    static constexpr double  kWeight     = 1.0 / 16.0;   // the pace's wait and the period
    static constexpr double  kRise       = 1.0 / 64.0;   // the slack's way back up
    static constexpr double  kSnapUs     = 250.0;        // a shorter lead is none: a timer is no more exact
    static constexpr int64_t kLateUs     = 500;          // the emit was over this long before the wait was

    // One joined emit: its wait for the pace; how long after the present before it the packet was
    // published; its Frame's steps and main half; and the time from that present to its own.
    void Emit(int64_t pacedUs, int64_t publishedUs, int64_t workUs, int64_t intervalUs) {
        const double paced = static_cast<double>(pacedUs);
        _pacedUs += (paced - _pacedUs) * kWeight;
        const double interval = static_cast<double>(intervalUs);
        if (_periodUs <= 0.0)
            _periodUs = interval;
        else   // one missed present counts as two periods at most
            _periodUs += ((interval < 2.0 * _periodUs ? interval : 2.0 * _periodUs) - _periodUs) * kWeight;
        Slack(paced + static_cast<double>(publishedUs) - static_cast<double>(workUs));
        if (_held < kHoldFrames) {
            ++_held;
            return;
        }
        const bool want = _pacedUs > (_on ? kOffUs : kOnUs);
        if (want == _on) return;
        _on   = want;
        _held = 0;
    }

    // The emit was over `us` before the wait for it.
    void Waited(int64_t us) {
        if (us > kLateUs) _slackUs = -_periodUs;
    }

    bool On() const { return _on; }

    // How long before the held present is due the next Frame starts, us (0: when it is done).
    int64_t LeadUs() const {
        const double lead = kMarginUs - _slackUs;
        return lead < kSnapUs ? 0 : static_cast<int64_t>(lead);
    }
    int64_t PeriodUs() const { return static_cast<int64_t>(_periodUs); }

private:
    void Slack(double us) {
        if (us < -_periodUs) us = -_periodUs;   // a hitch: no lead is longer than the period
        _slackUs = us < _slackUs ? us : _slackUs + (us - _slackUs) * kRise;
    }

    bool    _on       = false;
    int32_t _held     = 0;     // Frames since install or the last switch
    double  _pacedUs  = 0.0;   // smoothed wait of an emit for the pace
    double  _periodUs = 0.0;   // smoothed time from present to present
    double  _slackUs  = 0.0;   // the lowest slack of the last Frames
};

// THE CAP'S LEAD. The in-game frame cap is the pace the game sets itself: its deadline is known, so
// the Frame can start later than the last present. How long before the deadline it must start for its
// packet to be published on time, us: the longest steps + main half of the last Frames, fading, and
// a margin for the timer. The peak, not the mean: a lead that misses a long step shows it in the
// spacing of the presents.
class CapLead {
public:
    static constexpr double kMarginUs = 500.0;
    static constexpr double kDecay    = 1.0 / 32.0;

    void Frame(int64_t workUs) {
        const double work = static_cast<double>(workUs);
        _peakUs = work > _peakUs ? work : _peakUs + (work - _peakUs) * kDecay;
    }
    int64_t Us() const { return static_cast<int64_t>(_peakUs + kMarginUs); }

private:
    double _peakUs = 0.0;
};

}  // namespace RenderPipe
}  // namespace Ext
