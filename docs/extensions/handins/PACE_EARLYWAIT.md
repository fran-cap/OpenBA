# PACE_EARLYWAIT: the waits that pace a frame, before the clock is read

`ext.render_pipe`, with its render thread up. No flag. The sequential split and the faithful Draw are unchanged.

## Under a limiter or the display: `EarlyWait`

A Frame reads the clock and the input, runs its steps, gathers a packet and publishes it. A limiter, the display or
the GPU holds the emit, and the main thread waited for it at the next hand-off, after that reading: the wait was
age of the picture. It now waits right after the publish, and the next Frame starts then (`Driver::WaitEarly`).

That runs the two threads one after the other, so a Frame whose steps do not fit what the pace leaves would miss its
present. The wait therefore ends a **lead** before the held present is due (`early_wait.h`):

- the **slack** of an emit is the pace's wait that would be left in it had its Frame started when the present
  before it was done;
- the **lead** is 1 ms less the lowest slack of the last Frames (it rises again by 1/64 of the distance a Frame);
  0 joins the emit, above 0 the main thread sleeps until the lead (`Host::Rest`) and the emit stays in flight;
- the **gate**: on when the pace holds an emit for 2 ms on average, off under 0.5 ms, each state held for 120 Frames.
  A sleep that outlasts its emit sets the lead to the whole period, so a pace that went away costs one Frame.

The first version chose between "wait" and "do not" from the slack (on above 2 ms, off under 1). At 50x the slack of
a step Frame sits between the two, so the choice changed from second to second and the picture's age with it, by a
whole period each time.

A packet with frozen copies (`Packet::snapshot`) is never waited for early. The sim sees only a different moment of
the same clock: the fixed step and the accumulator are untouched.

### Numbers

Stress town, `--mode player`, Vulkan, RTSS limiting to 140 fps, 1800 frames a leg, throwaway probe builds of
a5c339de3 / the first version (0eb5c7a2d) / this one. Age = Frame start to Present done. Ranges are over the legs' second and third
600-frame rows. The first row holds the 120 Frames before the gate may open, at the base's age. Machine load CLEAN
unless noted; two legs of this version and one base leg at 50x were BUSY.

| speed | age, mean ms | sd of the age, ms | sd of the present interval, ms |
|---|---|---|---|
| 1x | 14.28 / 7.14 / 7.14 | 0.003-0.17 / 0.002 / 0.002-0.016 | 0.001-0.003 / 0.000-0.002 / 0.000-0.003 |
| 10x | 14.27 / 7.14 / 7.14 | 0.002-0.16 / 0.002-0.004 / 0.002-0.015 | 0.001-0.003 / 0.000-0.002 / 0.001-0.003 |
| 20x | 14.27 / - / 7.14 | 0.002-0.18 / - / 0.002-0.016 | 0.001-0.003 / - / 0.001-0.002 |
| 50x, row 2 | 14.23-14.26 / 9.4-9.7 / 7.18-7.24 | 0.26-0.34 / 3.3-3.4 / 0.26-0.36 | 0.001-0.12 / 0.20-0.22 / 0.20-0.31 |
| 50x, row 3 | 14.27-14.28 / 7.14 / 7.14-7.16 | 0.02-0.09 / 0.002-0.011 / 0.04-0.10 | 0.000-0.001 / 0.001-0.011 / 0.001-0.042 |

(1x first version: BUSY.) DirectX 11 behaves the same: 50x row 2 age 14.21 -> 7.16 ms (sd 0.35 -> 0.28), 10x 7.14 ms.

Frame rate at the limiter: 140.0 on both sides at 1x, 10x and 20x; 139.3-139.7 against 139.9 in row 2 at 50x, 139.9-140.0 in row 3.
Without a limiter (RTSS opted out) nothing changes: 10x 887.9 fps against 888.0 (four legs a side, the mean
of the rows), 50x 704 against 710 (two legs a side; the base's own two are 704 and 715).

### VSync on (Vulkan, FIFO, 144 Hz desktop display)

RTX 5080, a5c339de3 / this, 60 s of PresentMon with display tracking per leg, no external limiter in the process.
Normal new game, default rows, town view, legs A B B A at 1x and at 10x:

| | base | this |
|---|---|---|
| fps, 1x and 10x | 144.00 | 144.00 |
| present interval sd / max, ms | 0.05-0.06 / 7.2 | 0.05 / 7.3 |
| time on screen sd / max, ms (refresh 6.94) | 0.01-0.02 / 7.2 | 0.01-0.02 / 7.2 |
| dropped, or shown for more than 1.5 refreshes, of about 8625 | 0 | 0 |
| GPUBusy median, ms, 1x / 10x | 1.60-1.62 / 1.71-1.72 | 1.61-1.62 / 1.71-1.72 |
| DisplayLatency, ms | 20.55 or 27.48 | 20.55 or 27.48 |

DisplayLatency is one of two values, a refresh apart, for a whole run. Both exes get either one, two runs of each kind a
side: it is not this change. It starts at the previous present, so it does not see the early wait.

The age (Frame start to Present done) comes from a local probe build that also lets the stress town pick FIFO, which a
stress run otherwise never does: 1x 13.63-13.65 -> 13.12-13.13 ms, 10x 13.26-13.27 -> 12.74-12.78 ms, sd 0.39-0.42 -> 0.64-0.68
and 0.85-0.87 -> 0.89-0.94. The gate is open on every frame after the first window. So the gain under VSync is 0.5 ms,
not the period a limiter gives. On both sides the presents return to the render thread in pairs, about 1 and 13 ms
apart, while the display shows them evenly; that this is what keeps the gain small is a reading, not a measurement.

A limiter just under the refresh (RTSS at 140, VSync on; normal game at 1x only, one 60 s leg per column). With VSync on,
`DISABLE_RTSS_LAYER=1` does not take RTSS out: its DLL stays loaded and the limit holds until RTSS is closed or its limit
for the exe is 0.

| | base | this |
|---|---|---|
| fps | 140.01 | 140.00 |
| present interval sd / max, ms | 0.03 / 7.7 | 0.04 / 8.1 |
| shown for two refreshes, of about 8390 | 240 | 239 |
| dropped | 0 | 0 |
| GPUBusy median, ms | 1.36 | 1.37 |
| DisplayLatency, ms | 17.60 | 17.62 |

### The trade

The base starts a Frame two periods before its present and so hides a step of up to about 13 ms. One period
hides about 6, and the lead covers what the LAST Frames needed, not what the next one will. At 50x the steps of world frames 778 and 779
take 11.7 and 10.2 ms: the base's presents stay at 7.1 ms, these come out 12 and 9 ms apart. That is 3 to 10 late presents (over 1 ms) in the
1395 of row 2, 0 or 1 in the base; the first version had 3. No lead learned from past Frames removes it.

## Row or setting (AGENTS.md rule 2)

It is behaviour of `ext.render_pipe`, not of the platform layer: it exists only with that row's render thread, and the row's
switch (class A, live) turns it off. It adds nothing to the sim, the save or the picture's content. Ruled: no row and no key
of its own; the row's text says that the extra frame of latency is not there behind an fps limiter.

Not measured: a phone, a GPU-bound view.
