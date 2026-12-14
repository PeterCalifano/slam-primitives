# ID Domains and Frame ID Migration Plan

> **Superseded for implementation (2026-09-18):** The active
> [feature-track rework and consumer migration plan](2026-09-18_feature_track_rework_and_consumer_migration_plan.md)
> replaces this plan's inherited track/set hierarchy and extends the typed
> migration to the functional consumers. The checked items below remain a
> historical checkpoint.

> **Consolidation follow-up (2026-09-17):** The user directed the six previously
> excluded Prototype-A camera, observation, and batch files to join this ID
> migration handoff. The [Prototype-A data core consolidation plan](2026-09-17_prototype_a_data_core_consolidation_plan.md)
> supersedes this plan's exclusion and staged-only file counts; the validation
> below remains the historical migration checkpoint.

**Goal:** Give generic feature sets, feature tracks, and frames clear ID contracts across the header-only C++ library, generated bindings, and ROS messages. Finish with a validated, reviewable staged handoff; do not commit.

**Current checkout:** `feature/extend-visual-features-support`. At planning time, `CONTEXT.md` was modified and the Prototype-A ID, camera, observation, batch, and test files were untracked. Recheck this inventory before every staging step. Preserve unrelated work.

**Architecture:** `SetID` remains a `std::uint64_t` alias for generic sets. `CFeatureTrackID` wraps `std::uint64_t` and is the sole identity of a track, including when stored in `CFeatureSetBundle`. The bundle derives its ID type from its stored type through concepts. `CFrameID` is the native frame value; signed `FrameID` survives only at checked legacy conversion boundaries.

## Contracts and decisions

- `CFeatureSet<LocT, MAX_SIZE, IDT = SetID>` exposes `IDType = IDT`; `CFeatureTrack` uses `CFeatureTrackID` as that base ID type. No `CSetID` class and no second storage handle are introduced.
- A default object is unassigned. `isInitialized()` reports assignment, `getID()` throws `std::logic_error` while unassigned, and `setID()` assigns only once. Assigning to an already identified `CFeatureSet` cannot change or clear its ID. Freed bundle slots destroy their old object before reuse. The ID type and these operations are checked by `FeatureSetLike`; the ID concept requires value semantics, ordering, hashing, and explicit construction from `SetID`. Custom `FeatureSetLike` types must preserve their ID during in-place mutation.
- `CFeatureSetBundle<SetT>::allocate(SetT&&)` preserves an existing object ID. For an unassigned object it generates the next ID, starting at 1 and always above the highest ID previously inserted. Explicit IDs may arrive out of order; active duplicates are rejected. An explicit ID may be reused after `free`, but generated IDs are never reused. Exhaustion throws `std::overflow_error` without wrapping.
- `CCovisibilityGraph<MAX_FRAMES, FeatureIDT = SetID>` retains the generic default; track-specific users instantiate it with `CFeatureTrackID`. `SFeatureTrackSnapshot` uses `CFeatureTrackID` and rejects an unassigned track. The pre-existing `CFeatureTrackBatch` already used `CFeatureTrackID`; it was outside this migration-only checkpoint and joins the later consolidation handoff.
- `CFrameID` stores `std::uint32_t` and defaults to valid frame 0 to preserve fixed `std::array` storage and `std::span<const CFrameID>` access. Direct integral construction checks for negative values and overflow. Native frame APIs take and return `CFrameID`. Absence stays explicit through existing occupancy/optional results; no negative frame sentinel remains.
- Remove `CFeatureTrackID::fromLegacy(SetID)` and `toLegacy()`. Provide checked 32-bit narrowing for `SetID` and `CFeatureTrackID`; retain checked `CFrameID::fromLegacy(FrameID)` and `toLegacy()`. Implicit `SetID`/track-ID interchange remains forbidden. Since `SetID` is an alias, explicit construction from its raw value remains possible only at a domain-aware boundary.
- Generated facades and gtwrap declarations use numeric `uint64_t` track IDs and `uint32_t` frame IDs. Preserve automatic track allocation methods and add explicit-ID allocation forms. ROS `FeatureTrack2D.track_id` becomes `uint64`; `FeatureObservation2D.frame_id` becomes `uint32`. These are deliberate binding and ROS interface changes.

## Stage 0 — Record goal and establish the baseline

- [x] Create the active goal with the migration objective and no token budget.
- [x] Write this plan before source edits.
- [x] Add a narrow supersession note to `active_feature_cleanup_performance_plan.md`: its cleanup performance goal remains, while its `SetID` signature and source-compatibility assumptions require rebaselining after this migration.
- [x] Record a fresh status/index inventory and run the existing focused/full baseline tests; document any pre-existing failures before implementation.

**Baseline evidence (2026-09-17):** The index was empty; `CONTEXT.md` was modified; the Prototype-A headers/tests and this plan were untracked. The existing `build/` cache could not reconfigure because it retained `GTWRAP_SYNC_TO_MASTER=ON` without the required maintenance option. A fresh ROS-free, wrapper-disabled out-of-tree build configured and built with `CPU_ENABLE_NATIVE_TUNING=OFF`; `ctest --output-on-failure --parallel 3` passed 99/99 tests.

**Gate:** The plan and supersession note are reviewable, and the starting state is recorded. Do not edit production code before this gate.

## Stage 1 — Typed identity and allocation

- [x] Write failing Catch2/compile-time tests for 64-bit IDs, forbidden implicit mixing, generic versus track bundle ID types, unassigned access, one-time assignment, explicit and automatic allocation, out-of-order IDs, active duplicates, reuse after `free`, and 64-bit exhaustion.
- [x] Confirm the focused tests fail for the intended missing contracts.
- [x] Widen `SetID` and `CFeatureTrackID`, remove the misleading `SetID` conversion methods, and implement checked narrowing.
- [x] Constrain `FeatureSetLike` and the ID type with concepts. Parameterize `CFeatureSet` by ID type; make `CFeatureTrack` use `CFeatureTrackID`; update `CFeatureSetBundle` to preserve or generate the one typed ID. Review follow-up: enforce explicit custom ID construction and prevent assignment through a bundle reference from changing its ID.
- [x] Parameterize covisibility by feature ID type and use track IDs in track-specific graph paths. Update snapshots and verify the existing flat batch already uses track IDs.
- [x] Update C++ binding facades and gtwrap declarations to 64-bit numeric track IDs, including explicit-ID allocation. Widen the ROS track message field.
- [x] Run focused identity, bundle, graph, snapshot, and wrapper tests; compile every changed public header by itself. Record commands and results here before moving on.

**Stage 1 evidence (2026-09-17):** Each changed identity, set, bundle, snapshot, covisibility, and wrapper test was observed failing against the preceding implementation before its corresponding production change. The fresh ROS-free build then completed; CTest passed 108/108. All nine changed public headers compiled independently under C++20 with `-Wall -Wextra -Wconversion -Werror`. The gtwrap-enabled build with `wrap_dev` and sync disabled generated and compiled `slam-primitives_py`; its import CTest passed 1/1. The examples were updated after the full build exposed their old raw track-ID construction.

**Review follow-up:** An assignment through mutable bundle access changed a stored track's ID without changing its bundle key. A direct `CFeatureSet` assignment had the same gap. Both new Catch2 cases failed against the staged implementation, then passed after guarding copy/move assignment and using disengaged optional slots for free/reuse. A compile-time fake ID with an implicit `SetID` constructor also passed the old `BundleIdentifier`; the new negative assertion failed first, then passed after the concept required explicit conversion for strong IDs.

**Gate:** Native and binding ID paths compile, preserve the chosen allocation rules, and pass focused tests.

## Stage 2 — Frame identity

- [x] Write failing tests for frame-zero default value, valid 32-bit range, negative legacy rejection, track frame spans/lookups, graph window behavior, snapshot frame values, and binding frame values.
- [x] Confirm the tests fail for the intended old frame APIs or sentinel behavior.
- [x] Migrate native track, graph, and snapshot frame storage and APIs to `CFrameID`. Remove the graph's `-1` sentinel; retain `FrameID` only for explicit checked legacy conversion. Review follow-up: reject negative and overflowing values passed to direct `CFrameID` construction.
- [x] Update C++ binding facades and gtwrap declarations to numeric `uint32_t` frames. Change the ROS observation message field to `uint32`.
- [x] Run focused frame, graph, snapshot, wrapper, and ROS schema/build checks; compile changed public headers by themselves. Record commands and results here.

**Stage 2 evidence (2026-09-17):** The new default-frame test failed against the old `CFrameID` constructor; typed track/graph/snapshot and binding tests then compiled against the migrated APIs. The fresh ROS-free build completed and CTest passed 111/111 before the later bundle review case. The five changed frame-facing headers compiled independently under C++20 with `-Wall -Wextra -Wconversion -Werror`. The generated Python module built and imported. A direct Python flow with track ID `2^40` and frame ID `2^32-1` initially exposed an unregistered vector return; after enabling pybind11 STL conversion only in generated Python translation units, the same track/bundle/graph flow passed. The Jazzy overlay built both packages in disposable directories; `colcon test` completed and reported no registered tests. A source scan found signed `FrameID` only in its legacy alias and `CFrameID` checked conversion methods.

**Review follow-up:** Direct parenthesized construction from `-1` and `2^32` silently changed values in the staged version. A new Catch2 case failed first, then passed with a checked integral constructor. Floating-point and Boolean construction is rejected at compile time; a wide positive value in range is preserved.

**Gate:** No native public frame API still uses `FrameID`, except the documented legacy conversion methods.

## Stage 3 — Integration and handoff

- [x] Update examples and docs for the typed bundle/graph contracts, automatic versus explicit IDs, checked narrowing, and binding/ROS interface changes. Keep the cleanup performance plan's separate goal intact.
- [x] Run full CTest, standalone header compilation with warnings treated as errors, generated Python binding build/import tests, ROS overlay build, and a disposable installed consumer that exercises both set and track ID paths after review fixes.

**Stage 3 validation (2026-09-17):** A fresh ROS-free build passed CTest 112/112 after the full-pool duplicate regression. Ten changed public headers compiled individually under C++20 with `-Wall -Wextra -Wconversion -Werror`. The generated Python module rebuilt; its import and high-ID/frame behavior CTests passed 2/2. The latter round-tripped track ID `2^40` and frame ID `2^32-1` through track, bundle, and graph facades. The Jazzy colcon overlay built both packages; its test command completed with zero registered tests. A disposable installed `find_package(slam-primitives CONFIG REQUIRED)` consumer built and ran with both generic-set and track bundles, high IDs, strong frame values, and a track-typed covisibility graph. The generated Python vector conversion was a discovered binding gap; the revised header keeps that include conditional to Python-generated translation units. A clean worktree containing only the staged patch built and passed CTest 95/95; its generated Python module passed both binding CTests 2/2. The smaller native count excludes the pre-existing, untracked Prototype-A camera/observation tests.

**Post-review validation:** The current-tree CTest suite passed 115/115 with the three new runtime regressions. All ten changed public headers compiled independently under C++20 with `-Wall -Wextra -Wconversion -Werror`; the generated Python module rebuilt and both binding CTests passed. The Jazzy overlay rebuilt both packages after the native header change; `colcon test-result` reported zero registered tests. A fresh checkout containing only the staged patch passed CTest 98/98 and both generated Python binding CTests 2/2. Its installed headers built and ran in a separate `find_package` consumer exercising generic set IDs, strong track IDs, and the maximum `CFrameID`. MATLAB wrapper generation passed earlier; MEX compilation and MATLAB runtime were not run.
- [x] Check `git diff --check`, added machine-local paths, conflict markers, and stale ID claims. Inspect the complete index and separate staged from unstaged/untracked changes.
- [x] Stage only the reviewed allowlist, record exact validation evidence, and hand the staged diff to the user without committing.

**Migration-only handoff inventory:** The reviewed index then contained 32 migration files: plan/docs, examples, native headers, binding/ROS interfaces, and focused C++/Python tests. `CONTEXT.md` remained modified and unstaged. Six pre-existing Prototype-A camera/observation/batch headers and tests remained untracked and unstaged at this checkpoint; the consolidation plan now includes them. `git diff --check` and `git diff --cached --check` passed; the staged added-line scan found no machine-local paths, conflict markers, or stale template identifiers. No commit, tag, or push was made.

**Gate:** All required validation passes or each remaining failure is documented with its exact command, output, and scope. The active goal is complete only when the migration and handoff meet this gate.

## Scope boundary

Only this repository changes under this goal. Sibling frontend/backend consumers need a coordinated migration after this package is validated. The optional ROS overlay remains a message/build overlay; this plan adds no runtime ROS bridge.
