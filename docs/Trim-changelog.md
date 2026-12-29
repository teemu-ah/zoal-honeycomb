# Initial commit to improve trim wheel responsiveness and performance.

## Direct-dataref trim mode

Added an optional direct-dataref mode for the Bravo trim wheel. Profiles opt in
with `trim_wheels.mode: dataref`; profiles without that setting continue to use
the existing command-based trim behavior.

The direct mode resolves its configured trim dataref when the profile is set
up, verifies that it exists, is writable, and supports float access, then
precomputes the up and down increments. Each trim command Begin event reads the
current value, adds the direction-specific increment, clamps it to the
configured trim range, and writes it back. Continue and End events are ignored.
The per-event path avoids command-name lookups, repeated configuration
calculation, and per-click logging.

## Direct-trim profile configuration

Added YAML and profile-model support for these direct-mode fields:

- `dataref`: writable float dataref to adjust; defaults to
  `sim/cockpit2/controls/elevator_trim`.
- `min_trim` / `max_trim`: clamp limits; default to `-1.0` and `1.0`.
- `full_turns`: physical wheel turns from minimum to maximum; defaults to `10`.
- `detents_per_rotation_up` / `detents_per_rotation_down`: detents per wheel
  rotation; both default to `24`.

The increment per event is `(max_trim - min_trim) / detents / full_turns`.
Invalid ranges, non-positive or non-finite turn/detent values, and missing,
unwritable, or non-float datarefs are reported during profile parsing or setup
rather than silently falling back to command mode.

The profile YAML store and configurator API now parse, return, and save these
fields, preserving them across profile edits and reloads.

## Latency, missed-event, and main-thread work measures

Direct-dataref mode applies trim on the command Begin callback rather than
waiting for End (button release), removing the release-phase delay. The handler
uses separate up/down callbacks with the direction captured at registration,
so it does not need to decode the direction string for each direct-mode event.
Begin is the only phase that changes trim; Continue and End are ignored to
prevent repeated changes while a command remains held.

Work needed to configure direct trim is moved out of the click path: profile
setup resolves and validates the dataref and computes direction-specific
increments once. A direct-mode click then performs only the cached-state
checks, one float read, the add-and-clamp calculation, and one float write on
X-Plane's main thread. It does not search for a command, rebuild trim settings,
inspect aircraft selectors, or emit a per-click log.

These measures reduce handler latency and avoid extra work that could delay
subsequent callbacks. They cannot recover a button event that X-Plane does not
deliver to the plugin; this implementation still relies on X-Plane invoking
the registered command handler for each input. Command mode retains its
existing release-phase and acceleration behavior.

## Trim configurator UI

Added a trim mode selector with the existing **Commands** mode and the new
**Direct Dataref** mode. Direct mode exposes the dataref, range, turns, and
direction-specific detent settings, with their defaults and basic validity
feedback. The Full Turns helper text identifies its default as
**Default (C172):**.

## Documentation and verification

Updated the profile guides to describe direct-dataref trim configuration,
defaults, event handling, and validation. Added tests for direct trim steps,
clamping, Begin-only behavior, profile reload/configuration, invalid settings,
and YAML/API round trips. The native tests, configurator build, and macOS
plugin build passed during implementation.

# Commit to add Bravo HID mode as experimental macOS source option for trim.

## Bravo HID trim input

Added an opt-in Bravo HID input source, separate from the selected trim output
mode. Existing profiles continue to use X-Plane command input by default. HID
input is experimental and currently enabled only on macOS; other platforms
report that this input is not yet validated.

The reader in [bravo_trim_input.cpp](../../src/bravo_trim_input.cpp) opens the
Bravo and reads input reports on a dedicated worker thread. It does not call
X-Plane APIs. The decoder in
[bravo_trim_decoder.cpp](../../src/bravo_trim_decoder.cpp) recognizes the
measured 18-byte report: byte 14 bit `0x40` is trim up and bit `0x20` is trim
down. It generates an event on each rising edge, not on release. The first
report establishes the baseline without producing an event, so a movement
before that baseline may be missed. Invalid report lengths and simultaneous
new up/down transitions are counted for diagnostics instead of being treated
as ordinary trim events.

## Ordered input queue and per-frame processing

The HID worker places direction and monotonic timestamp in a mutex-protected,
bounded queue of 256 events. Events retain their arrival order, including
reversals; they are not reduced to a net direction. Overflow, invalid reports,
ambiguous transitions, and input failures are reported through the
main-thread controller. If the device read fails, queued events are discarded.

[main.cpp](../../src/main.cpp) registers a separate lightweight flight-loop
callback for trim and returns `-1` to schedule it on the next flight loop.
The existing roughly 100 ms LED and command loop is not accelerated. The
trim callback drains the HID queue and performs dataref and command operations
on X-Plane's main thread. This keeps HID reads and per-pulse logging off the
main-thread input path, but processing can still be delayed by up to a frame
or more if the simulator stalls.

## Input selection and lifecycle safety

The `trim_wheels.source` profile field selects `xplane` or `hid`; an omitted
source uses X-Plane. HID input requires either `dataref` or `command_hold`
output, while `command_hold` requires HID. With HID selected,
[commands.cpp](../../src/commands.cpp) ignores this plugin's X-Plane trim
command callbacks to avoid applying those callbacks in addition to the HID
events. Other independently assigned X-Plane trim commands can still move
trim and cause duplicate input.

The controller ends any active hold and stops the reader on profile reload,
aircraft change, plugin disable, and plugin stop. It also ends a hold when the
reader reports a failure. The trim flight loop is unregistered on disable or
stop. There is no automatic switch back to X-Plane command input or automatic
reconnect after a read failure; reconnect the device and reload the profile or
re-enable the plugin.

## Shared HID access and LED-thread contention

On macOS, HIDAPI is initialized for non-exclusive opens so X-Plane and this
plugin can share the Bravo. Input and LED handles have separate lifetimes, and
the shared open helper serializes opens and captures HIDAPI's global error
text safely. The existing LED worker now sleeps for 5 ms while disconnected,
without a loaded profile, or with no pending LED change instead of hot-spinning.
Its existing 100 ms pause after a send remains unchanged.

## HID direct-dataref output

HID events can use the existing validated direct-dataref runtime. For each
event, the per-frame controller reads the cached writable float dataref,
applies the cached direction-specific increment, clamps it, and writes the
result. The existing formula remains
`(max_trim - min_trim) / detents_per_rotation / full_turns`. Both up and down
detent defaults are `24`; explicit profile values override them.

## HID command-hold output and direction normalization

Added the separate `command_hold` output for aircraft that require trim
commands. The controller resolves the up/down commands when configuring the
active HID profile. A pulse begins the corresponding command or extends its
deadline; a reversal ends the current command before beginning the other.
Holds expire on a flight-loop callback. Remaining hold time discarded by a
reversal and pulse time truncated by the cap are logged.

`hold_ms` defaults to 50 ms and `hold_cap_ms` to 200 ms. The base hold is
normalized for each direction as `hold_ms * 24 / detents_per_rotation`. With
up set to 48 and down to 24, the default base adds 25 ms per up pulse and
50 ms per down pulse. Counts default to 24 in both directions and must be
configured for the actual device. Hold and cap must be positive integers,
the hold cannot exceed the cap, and the cap cannot exceed 60000 ms. Invalid
counts or durations are rejected; fractional-millisecond normalized holds
are retained when supported by the clock.

The cap bounds accumulated hold time rather than guaranteeing a particular
trim displacement. Aircraft command rates, flight-loop timing, reversals, and
the cap can all affect the result. Legacy command acceleration and ToLiss
command-hold behavior remain on the existing X-Plane input path; optional HID
speed acceleration was deferred.

## Profile persistence and configurator

Extended the C++ profile model, YAML parser/store, configurator JSON API, and
TypeScript model with `source`, `hold_ms`, and `hold_cap_ms`. Existing
direction-specific detent fields are also used by command-hold normalization.
The parser validates source/output combinations and command-hold settings;
the store and API preserve these values when profiles are saved and loaded.

The Trim Wheel Behavior UI now has a **Trim Input** selector and offers
**Command Hold** or **Direct Dataref** when HID is selected. Command Hold
exposes the command pair, base hold, maximum hold, and up/down detent counts.
The UI shows the normalization formula and validates the displayed numeric
settings. It also shows the requested two-line X-Plane joystick assignment
instructions for the Bravo trim buttons. The earlier unbind/no-fallback
warning was removed from the UI; the independently assigned-command and
failure limitations still apply.

## Documentation and verification

Updated [PROFILES.md](../../PROFILES.md) and
[docs/profiles.md](../profiles.md), and recorded the design and initial
hardware observations in [HID-mode-plan.md](HID-mode-plan.md). Added focused
tests for report decoding and baseline handling, queue ordering and overflow,
dataref ordering and clamping, command holds and normalization, cap and
reversal behavior, cleanup, source gating, validation, and YAML/API
round-trips. The targeted native tests and configurator build passed, and the
macOS plugin and UI bundle were built. The macOS link reported the existing
warning that the SkyScript dylib targets macOS 26 while the plugin targets
macOS 12.

A hardware test opened shared Bravo input and LED handles and successfully
sent an LED report. The user subsequently verified Bravo HID trim in X-Plane.
That verification does not establish behavior on Windows or Linux, at all
frame rates, or for every aircraft.

## Fast-wheel diagnostic and remaining limitation

A later non-exclusive HID capture compared approximately one slow and one
fast rotation in each direction. It observed 47 slow-up versus 15 fast-up
pulses, and 25 slow-down versus 11 fast-down pulses. Fast pulses arrived about
100 ms apart. This suggests a limit in the device/OS HID reporting path, but
the capture does not distinguish the device, driver, and HID stack or prove
the cause. It also did not reproduce a decrease in observed pulse rate: the
fast runs produced pulses faster than the slow runs, despite producing fewer
per rotation. No plugin queue-overflow warning was found in the simulator log.

Neither output mode can reconstruct exact wheel movement from pulses that
were not observed. Further testing is needed to explain the reported slowdown
at higher speeds and to determine whether any alternative input is available.

# Configurator browser startup timing mitigation

The configurator now prepares its profile API at plugin startup but defers
SkyScript initialization and browser-window creation until the first
Configurator click. Active-profile state is retained before the browser
exists, and subsequent openings reuse the same window. If window creation
fails, the error is logged and a later click can retry. Shutdown does not call
SkyScript or unregister the window callback when no browser was created.

Added initialization and shutdown logs and focused lifecycle tests. This is a
mitigation to test for the intermittent startup failure: both observed CEF
renderer crashes reported `frame_impl.cc(609): connection retry failed`.
It does not establish that HID caused the failure or that delaying browser
creation resolves it. Trim input and output behavior are unchanged.
