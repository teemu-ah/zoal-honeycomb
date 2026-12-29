# HID trim mode plan

## Current baseline

The `HID-events` branch is clean. Direct-dataref mode already exists, but it
receives trim events through X-Plane commands. Command mode still handles trim
on `End` and performs per-click logging and command lookups in
[commands.cpp](../../src/commands.cpp), so the earlier option D was implemented
only for the direct-dataref path, not command mode.

Separate **input source** from **trim output**:

```text
Bravo HID input ──→ ordered detent queue ──→ per-frame callback ──→ dataref or command
X-Plane commands ────────────────────────────→ existing behavior
```

This lets users opt into direct HID input while retaining the existing
X-Plane-command path as a fallback.

## A. Read trim input directly from the Bravo

### Proposed design

Extend [HidManager](../../src/hid_manager.cpp) with a dedicated input reader:

1. Enumerate Bravo HID interfaces and open the correct input interface.
2. Read reports continuously on a worker thread using `hid_read_timeout`.
3. Decode the trim-up and trim-down transitions into **ordered, timestamped
   detent events**.
4. Put those events into a thread-safe queue. Do not call XPLM from the worker
   thread.

The report layout and whether each physical detent produces a reliably
observable transition must be measured first; the current code only sends LED
feature reports. A short diagnostic capture while turning one rotation in each
direction can establish the report ID, bits, polarity, and actual event count.

### Important platform detail

The vendored macOS HIDAPI opens devices **exclusively by default**. Before
opening the input device, configure non-exclusive access after `hid_init`, as
documented in [hidapi_darwin.h](../../third_party/hidapi/hidapi_darwin.h).
Verify that X-Plane still receives axes and other buttons and that LED writes
continue to work. Windows and Linux also need shared-access, permissions, and
reconnect testing.

Keep input and LED handle ownership explicit; the current LED loop repeatedly
opens the device and hot-spins while idle. The input reader must not depend on
that loop's 100 ms delay.

### Avoid duplicate input

Add an explicit input-source setting, for example `xplane` or `hid`, defaulting
to `xplane`. When HID is selected, ignore this plugin's trim command callbacks
and tell the user to **unbind the physical trim buttons in X-Plane**. Ignoring
our callbacks alone cannot prevent an independently assigned X-Plane trim
command from moving trim a second time.

On disconnect, profile change, disable, or stop: stop accepting events, discard
stale queued input, and release any active trim command. Report reader failures
and queue overflow explicitly.

## B. Process input every flight loop

Register a **separate lightweight flight-loop callback** rather than making the
entire LED/AP loop run every frame. The existing loop returns `0.1`,
approximately 100 ms ([flight_loop.cpp](../../src/flight_loop.cpp)). Returning
`-1` schedules the new callback for the next flight loop according to the
[X-Plane SDK](https://developer.x-plane.com/sdk/XPLMProcessing/).

On each callback:

1. Drain queued detents in arrival order.
2. Use their monotonic timestamps to calculate recent turn speed if
   acceleration is enabled.
3. Apply each event using the active output mode.
4. Advance or end any command hold.

**Keep event order**, rather than simply netting up and down counts: reversing
direction near a trim limit can produce a different result if events are
combined.

Use a bounded queue and expose overflow diagnostics rather than silently
dropping events. On profile/aircraft changes, clear queued events so movement
from the previous aircraft cannot affect the new one. Unregister the callback
and stop/join the reader during shutdown.

A per-frame consumer can add up to roughly one frame of delay after HID input;
it is not automatically lower-latency than the existing immediate X-Plane
callback. Its advantage is that it can consume all HID events collected between
frames without requiring XPLM calls from the worker.

## C. Apply trim reliably

### Dataref output

Reuse the existing prevalidated dataref and per-direction step calculation. For
each detent, apply:

```text
step = (max_trim - min_trim) / detents_per_rotation / full_turns
new value = clamp(current value ± step, min_trim, max_trim)
```

Read and write through XPLM on the main thread. This is already implemented for
command-originated events; the new part is feeding it HID detents. Retain the
configurable dataref because custom aircraft may not use the standard one.

### Command output

For aircraft that require commands, use a separate **time-based hold strategy**,
not repeated `XPLMCommandOnce` calls in one frame:

- Resolve the configured up/down commands when the profile loads.
- Convert each detent into a configured amount of command-hold time.
- Begin the appropriate command on the main thread, extend its duration for
  further same-direction input, and end it when its time budget expires.
- On reversal, end the current direction before beginning the other.
- End holds on disconnect, disable, profile change, and plugin stop; bound
  accumulated hold time and report failures.

The hold time per detent needs aircraft-specific calibration. A held command
has an aircraft-defined trim rate: the plugin cannot guarantee exact trim
displacement or make that rate exceed the aircraft's own maximum. This should
be an explicit output option, preserving existing command-mode and ToLiss
behavior until configured and tested.

### Acceleration

The earlier proposal included a speed multiplier over a short timestamp window.
Make this **optional and disabled by default**: fixed steps preserve the current
direct mode's predictable "one detent = one step" behavior. If enabled,
calculate speed from HID timestamps, not frame arrival times, and reset the
acceleration state after a pause or direction change.

## Validation before rollout

- **Hardware capture:** count detents for slow and fast single rotations in
  both directions; compare physical count, decoded events, queued events, and
  applied events. Test several frame rates.
- **Unit tests:** report decoding, startup with a button already held, rapid
  reversals, ordering at limits, queue overflow, profile changes, disconnects,
  and hold cleanup.
- **Simulator tests:** verify no duplicate movement, no loss of axes/LEDs,
  correct aircraft-specific output, pause/reload behavior, and measured
  input-to-trim latency.
- **Platform tests:** macOS, Windows, and Linux; do not assume macOS HID
  behavior generalizes.

## Captured hardware and implementation decisions

On the user's Bravo, a non-exclusive macOS HID capture produced 18-byte input
reports. Byte 14 bit `0x40` pulsed for trim up and bit `0x20` for trim down.
One rotation produced 48 up pulses and 24 down pulses, as confirmed by the
user. These observations do not establish the report layout on other platforms
or guarantee that every pulse will be captured at higher speeds.

The user selected a default base command hold of 50 ms per pulse at 24 pulses
per rotation, with a 200 ms maximum accumulated hold. Command hold time is
normalized using the configured pulse count for each direction. Optional HID
acceleration is deferred, so fixed steps should be used.

The production-reader smoke test subsequently observed 47 up and 23 down
pulses in approximately one rotation in each direction, with no reported
queue overflow or malformed reports. No simultaneous raw-reader comparison
was performed, so the one-pulse difference is not attributable to a specific
cause. The HID default was initially set to 48 up and 24 down; it was later
changed to 24 in both directions, matching the X-Plane input defaults.
