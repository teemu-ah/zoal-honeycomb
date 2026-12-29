# Proposed HID-events commit transfer

Status: approved and executed on zoal `HID-events`. The source repository was
not modified. No builds, tests, dependency installation, or hardware checks
were run. Nothing was pushed.

## Scope and verified baseline

- Source: `/Users/temes/Developer/zoal-honeycomb-2.1.1-temes`, branch
  `HID-events`, currently `c1ad85f173a67678acca0196318da2bc1c05d015`.
- Destination: `/Users/temes/Developer/zoal-honeycomb`, branch `HID-events`,
  currently `efb794e`.
- Transfer the non-`docs/` changes introduced by
  `794db2e9bc27dd9f1de96592d5007288cda8d94e` and
  `ca2d896b2b3feb539ce4dce7a79076e5f0c5f2dd`.
- The combined transfer touches 28 non-`docs/` paths: 24 under `src/`, two
  frontend source files, `makefile`, and root `PROFILES.md`.
- Git tree comparison confirms that destination source matches the first
  commit's parent except for the double-click threshold in `src/commands.cpp`.
  Destination uses 200 ms; the historical source parent and `ca2d896` use
  500 ms. Later source cleanup `c1ad85f` restores 200 ms.
- Recommended parity target: current temes `HID-events` source, retaining
  destination's 200 ms threshold. This imports the requested commits' changes
  without importing an unrelated historical behavior difference.
- Root `PROFILES.md` lacks the source parent's direct-dataref documentation.
  Include that directly related prerequisite section before the HID section,
  so the final root guide matches temes. It is not inside `docs/`.

## Commit sequence

### 1. `feat(trim): persist and validate HID source and command-hold settings`

Files: `src/types.h`, `src/trim_hold.h`, `src/profile_loader.cpp`,
`src/profile_store.cpp`, `src/profile_store_test.cpp`, `src/config_api.cpp`,
`src/config_api_test.cpp`, and the invalid-settings hunk in
`src/commands_test.cpp`.

- Add source, hold duration, and hold cap to the native profile model.
- Parse and validate `xplane`/`hid` input and allowed output combinations.
- Introduce shared per-direction hold normalization, including positive finite
  detent counts, positive integer durations, hold <= cap <= 60000 ms, fractional
  clock durations, and cap diagnostics.
- Preserve fields through YAML storage and configurator JSON API.
- Carry over the existing validation and persistence test changes with the
  implementation. Keep the HID command-callback test for commit 5.
- This commit prepares configuration but does not activate HID input.

Dependencies: none.

### 2. `fix(hid): share Bravo access and reduce idle LED worker contention`

Files: `src/hid_manager.cpp`, `src/hid_manager.h`, and the existing-test comment
updates in `src/hid_manager_test.cpp`.

- Serialize Bravo opens and capture HIDAPI's global open error under the same
  lock; reuse this helper for probe, LED sends, and exit.
- Configure non-exclusive macOS opens after HIDAPI initialization.
- Sleep 5 ms while disconnected, without a loaded profile, or without pending
  LED changes; preserve the existing 100 ms post-send pause.
- Retain separate handle lifetimes and existing error behavior.
- Defer the new reader include and shared input/LED coexistence test to commit
  3, where their reader dependency exists.

Dependencies: none.

### 3. `feat(trim): read ordered Bravo HID pulses on a worker thread`

Files: `src/bravo_trim_decoder.cpp`, `src/bravo_trim_decoder.h`,
`src/bravo_trim_decoder_test.cpp`, `src/bravo_trim_input.cpp`,
`src/bravo_trim_input.h`, and the remaining changes in
`src/hid_manager_test.cpp`.

- Decode the measured 18-byte report, byte 14 up/down rising edges, initial
  baseline, malformed lengths, and simultaneous new transitions.
- Add the macOS reader, stop/join lifecycle, monotonic event timestamps, and
  mutex-protected 256-event ordered queue.
- Preserve reversals rather than reducing to a net direction.
- Count overflow/invalid/ambiguous input and discard queued events on failure.
- Explicitly report unsupported platforms; do not add reconnect or fallback.
- Carry decoder tests and the existing conditional hardware coexistence test.
  Queue tests remain in their original controller test file in commit 4,
  avoiding temporary files or rewriting the imported tests.

Dependencies: commit 2.

### 4. `feat(trim): apply HID pulses through dataref and normalized command holds`

Files: `src/hid_trim_controller.cpp`, `src/hid_trim_controller.h`,
`src/hid_trim_controller_test.cpp`.

- Resolve/cache the selected dataref runtime or trim command pair.
- Drain ordered events on the simulator main thread and apply per-event
  clamped dataref updates.
- Begin/extend command holds; end the old command before reversing direction;
  expire holds on a controller tick.
- Apply normalized per-direction duration and cap; report cap truncation,
  interrupted holds, queue diagnostics, and input failures.
- End active holds and stop input on reset.
- Preserve all imported queue/controller tests together: ordering, overflow,
  failure, clamping, reset, invalid configuration, normalized/fractional holds,
  cap, reversal, and disconnect.
- This commit introduces the controller without yet wiring it into the plugin.

Dependencies: commits 1 and 3.

### 5. `feat(trim): integrate per-frame HID processing and lifecycle cleanup`

Files: `src/main.cpp`, `src/commands.cpp`, and the remaining HID source-gating
test and main registration in `src/commands_test.cpp`.

- Add the reader/controller to the composition root.
- Register a separate next-flight-loop trim callback using `-1`; leave the
  existing LED/command loop's scheduling unchanged.
- Reset on profile reload, profile-loader cleanup, and aircraft-change
  notification; unregister/reset on disable and stop.
- Suppress this plugin's X-Plane trim callbacks when HID is selected.
- Preserve the existing 200 ms double-click threshold and legacy X-Plane trim
  behavior; do not replace the whole source file from historical `ca2d896`.
- Carry the source-gating test with the behavior it verifies.

Dependencies: commit 4.

### 6. `feat(configurator): expose experimental HID trim input and hold controls`

Files: `frontend/src/models.ts`,
`frontend/src/components/trimWheelConfiguration.tsx`.

- Add source and hold fields to the TypeScript model.
- Offer input selection and source-compatible output modes.
- Expose command pair, base/max hold, and direction-specific detent controls.
- Preserve the imported numeric validation, normalization explanation, source
  sanitization, and two-line X-Plane joystick instructions exactly.
- Hide legacy acceleration controls for command-hold mode.
- Do not correct unrelated UI wording or alter the warning design during an
  exact-source transfer.

Dependencies: commits 1 and 5.

### 7. `fix(configurator): defer browser initialization until first opening`

Files: `src/configui.cpp`, `src/configui.h`, `src/configui_test.cpp`, `makefile`.

- Transfer the complete non-`docs/` portion of `ca2d896` as one cohesive fix.
- Prepare/reload profile API state at startup without initializing SkyScript.
- Create the browser lazily, retain active-profile state, reuse successful
  windows, and log failures so a later opening can retry.
- Make shutdown/destruction safe when no browser was created and idempotent
  after successful creation.
- Carry lifecycle stubs/tests and their specific `configui.o` link dependency
  together. No additional HID build rules are required: existing source
  wildcard rules already discover the new native files.
- Describe this as a startup-timing mitigation, not a proven CEF crash cure.

Dependencies: none within this transfer; independent of HID implementation.

### 8. `docs(profiles): document direct trim and experimental Bravo HID modes`

Files: root `PROFILES.md` only.

- Restore the missing direct-dataref section from the source baseline.
- Carry the requested commit's HID dataref/command-hold examples, defaults,
  normalization, validation, cleanup, and platform/failure limitations.
- Preserve the source guide's warning about independently assigned X-Plane
  commands; do not reconcile the differing UI instructions during this port.
- Do not copy, update, delete, or rename anything under `docs/`.
- Do not add release notes to `Changelog.txt`, because neither requested commit
  changes that file. The commit bodies supply the requested transfer history.

Dependencies: commits 5 and 6 for documenting the integrated feature.

## Commit documentation

Each commit body will explain:

1. What changes and why this boundary is independently reviewable.
2. Compatibility/default behavior and relevant limitations.
3. Which implementation tests were transferred, if applicable.
4. `Validation: not run (requested); static diff/tree verification only.`
5. `Source-commit:` with the full originating hash (commit 1-6 and 8 use
   `794db2e...`; commit 7 uses `ca2d896...`).

Use source provenance rather than a cherry-pick trailer claiming an unchanged
one-to-one cherry-pick. Add the standard Copilot co-author trailer.

## Execution and acceptance checks after approval

1. Recheck source/destination branch tips and clean worktrees. Stop for new
   conflicting changes rather than overwriting them.
2. Apply reviewed source hunks into destination in the above order. Preserve
   source file bytes, modes, and existing EOF/newline conventions. Stage only
   each commit's declared paths/hunks.
3. Use static patch/diff checks only. Do not build, run tests, install packages,
   start X-Plane, or access Bravo hardware.
4. Compare destination's final tracked paths, blob IDs, and file modes under
   `src/` and `frontend/`, plus `makefile`, against current temes `HID-events`.
   Require zero differences, including tests, and no extra/missing source files.
5. Require root `PROFILES.md` to match the source guide.
6. Require destination's `docs/` subtree tree ID to remain unchanged from
   `efb794e`, and require all destination paths outside the declared transfer
   set to remain unchanged.
7. Review the eight commit boundaries/messages and leave a clean destination
   worktree. Do not push.

## Explicit parity boundary and approval decision

The recommended plan makes all tracked application source and the makefile
identical to current temes `HID-events`. It also makes root `PROFILES.md`
identical. It does not make the entire non-`docs/` repository tree identical:
the pre-existing differences in `Changelog.txt`, destination-only
`profiles/B744F.yaml`, and destination-only `build/xa-honeycomb/mac_arm.xpl`
remain. None is changed by the requested commits.

If historical parity with `ca2d896` is intended instead, the double-click
threshold must become 500 ms. That is a separate baseline-alignment change,
not part of either requested commit, and needs explicit approval. It would
also intentionally differ from the current temes branch.

Approved: the eight-commit split, current-branch source parity with 200 ms
retained, the directly related root-guide prerequisite, no `docs/` changes,
static-only verification, and no push.

## Execution result

The approved sequence was committed locally:

| Step | Commit | Change |
| --- | --- | --- |
| 1 | `d44e31d` | Profile settings, validation, normalization and persistence |
| 2 | `20cd5ba` | Shared HID access and LED-worker idle handling |
| 3 | `9219ddd` | HID decoder, worker reader and ordered queue |
| 4 | `e931302` | Dataref and normalized command-hold controller |
| 5 | `ecba843` | Per-frame integration, source gating and lifecycle cleanup |
| 6 | `82698ba` | Configurator HID trim controls |
| 7 | `ed76b3e` | Deferred browser initialization and lifecycle tests |
| 8 | `034a36f` | Root direct-dataref and HID profile documentation |

Destination HEAD: `034a36fff0865f5547447357844419bcfd1a4c11`.

Static verification passed:

- All tracked paths, blob IDs and file modes under `src/` and `frontend/`, plus
  `makefile` and root `PROFILES.md`, exactly match source
  `c1ad85f173a67678acca0196318da2bc1c05d015`.
- The destination `docs/` tree remains
  `4b7fe52e7e680c1f7e08370dc67944e8d23b700d`.
- All tracked paths outside the approved 28-path inventory are unchanged.
- There are exactly eight new commits, with reviewed path boundaries,
  provenance, validation notes and co-author trailers.
- Per-commit and aggregate whitespace/diff checks passed.
- Both source and destination worktrees are clean.

Execution corrected the planning inventory's arithmetic from 29 paths / 25
native files to 28 paths / 24 native files. The declared files and approved
scope did not change.
