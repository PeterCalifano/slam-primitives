# Feature Track Rework and Consumer Migration Plan

**Goal:** Make a feature track a value type whose keypoints and frame IDs cannot be
mutated separately; keep generic set, track, and frame identity distinct; repair the
reviewed covariance and covisibility defects; and migrate the functional C++,
binding, and ROS consumers without a practical regression. This is the active
goal-based implementation checklist. Update each checkbox and its evidence as work
finishes. Do not commit, push, change dependency pins, or overwrite unrelated work.

**Supersedes:** The completed [ID-domain migration](2026-09-17_id_domains_and_frame_id_migration_plan.md)
and [Prototype-A consolidation](2026-09-17_prototype_a_data_core_consolidation_plan.md)
plans are historical checkpoints. This plan revises their inherited track/set
design and extends migration to consumers. The separate
[active-feature cleanup performance plan](active_feature_cleanup_performance_plan.md)
remains open; rebase its typed signatures after this work, without doing its
benchmark or cleanup optimization here.

## Decisions and scope

- `SetID` is the numeric identity of a generic `CFeatureSet`.
  `CFeatureTrackID` is a distinct strong identity of a `CFeatureTrack`.
  A bundle derives its key type from the stored object. No general
  `SetID`-to-track conversion API or implicit conversion is allowed.
- `CFeatureSet` and `CFeatureTrack` are independent value types with common
  behavior expressed by a small bundle-storage concept. There is no runtime
  base class, inherited `addKeypoint`, or mutable access path that can split
  a track's keypoint/frame pairs. The track has one count, stores each pair
  through `addKeypointToTrack`, requires strictly increasing frame IDs, and
  retains the existing terminated-append no-op behavior. Assignment to an
  identified object must preserve its ID or reject the operation before mutation.
- Native frame-bearing APIs use `CFrameID`; expected absence uses
  `std::optional<CFrameID>` or a separate presence flag. Automatic step uses a
  separate method, not the numeric `-1` sentinel. Binding-facing track-ID
  vectors use exact `uint64` Eigen values, and frame arguments use `uint32`.
  Lost-feature indices remain indices. ROS tracked-feature IDs use `uint64`;
  ROS frame values use `uint32` with explicit presence wherever absence exists.
- Camera and observation covariance validation rejects non-finite,
  nonsymmetric, or indefinite matrices at every finite scale while accepting
  valid large and singular positive semidefinite matrices.
- Covisibility's reverse index records each visibility once and uses current
  logical frame positions after ring eviction. Duplicate live frame IDs are
  rejected. Preserve the reverse index for the later cleanup performance goal.
- Search/edit only main repositories, except the specifically approved
  `nav-backend-worktrees/major-implement-navbackend-cpp`, its nested
  `lib/gtsam_spaceNav`, and
  `SLAM-repos/gtsam_spaceNav-worktrees/native-triangulation-for-cpp-navbackend`.
  Exclude submodules, other worktrees, `nav-frontend`, and `gtsam_spaceNav_dev`.
  `space-nav-loop-closures` is a build/test consumer; edit it only if a real
  incompatibility appears.

## Stage 0 — Record work and prechange behavior

- [x] Create the active goal and write this detailed plan before source edits.
  Goal objective: track invariants, ID/frame migration, covariance/index fixes,
  coordinated consumers, and practical no-regression checks.
- [x] Recheck the repository roots, branches, HEADs, indexes, and dirty paths.
  On 2026-09-18 the slam-primitives index is empty, despite the older
  consolidation plan's historical staged status; its 39 source/doc/test paths
  are currently unstaged or untracked, plus modified `CONTEXT.md`. Frontend
  has 40 dirty paths, pyramidal KLT is clean, loop closures has 5 dirty paths,
  backend root has 108 dirty paths, and each approved GTSAM copy has the same
  three untracked directory-level entries. Preserve all unrelated changes.
- [x] Establish the runnable prechange baseline in disposable out-of-source
  trees, without changing source or pins. Evidence from 2026-09-18:
  slam-primitives current tree 116/116 CTests; its Jazzy overlay built two
  packages with zero registered tests. `nav-frontend-cpp` current source
  built against pre-migration slam-primitives HEAD and passed 35/35 CTests
  plus 5/5 Jazzy tests; it does not compile against the current migrated API.
  Pyramidal KLT likewise passed 130/130 CTests plus 16/16 Jazzy tests against
  pre-migration HEAD and fails against the candidate API. Loop closures passed
  126/126 CTests and 9/9 Jazzy tests against the candidate API. The backend
  GTSAM copy passed 114/114 registered CTests and the native GTSAM worktree
  passed 251/251; each full build fails only at the untracked triangulation
  benchmark's undeclared slam-primitives include. The backend worktree cannot
  link its unregistered `TriangulateDLT`, `TriangulateLOST`, and
  `TriangulateLOSTU` calls. Those pre-existing build gaps are explicit work
  items below, not acceptable final regressions.
- [x] Before each repository edit, record the exact affected-path allowlist
  and verify those paths' current index/dirty state. Keep all generated build,
  install, ROS, and wrapper output under disposable locations. Current
  slam-primitives edits are confined to the native feature, graph, covariance,
  focused test, and plan paths listed in Stages 1–2; their pre-existing status
  was inspected before edits. All builds remain under `/tmp`.

## Stage 1 — Make native feature and ID contracts coherent

- [x] Add a regression showing that inherited `addKeypoint` can create a
  keypoint without a frame and a regression showing that assignment through
  a bundle reference cannot desynchronize track data or replace its ID.
  Add compile-time checks proving generic sets and tracks have distinct IDs.
- [x] Make `CFeatureSet` a standalone generic `SetID` value type. Remove its
  ID template parameter and track-specific inheritance language. Keep its
  fixed-capacity behavior, one-time ID assignment, guarded copy/move
  assignment, and existing generic-set tests.
- [x] Implement independent `CFeatureTrack` storage and public operations:
  one valid-pair count; `getKeypoint`, `getKeypoints`, `size`, `capacity`,
  `getFrameIDs`, `getKeypointAtFrame`, termination, labeling, LiDAR, and typed
  ID. Reject a non-increasing frame on an active track before mutation;
  preserve capacity termination and the existing no-op after termination.
  Guard copy/move assignment for an assigned track ID.
- [x] Rename/refine `FeatureSetLike` to a bundle-neutral concept (for example
  `BundleStorable`) that accepts both independent value types without exposing
  a shared runtime hierarchy. Update bundle, tests, wrapper facades, examples,
  snapshots, and documentation. Keep automatic and explicit allocation rules
  and high-ID behavior.
- [x] Run focused feature-set, track, bundle, snapshot, concept, wrapper-facade
  and high-ID tests; compile every changed public header by itself with C++20
  and `-Wall -Wextra -Wconversion -Werror`. Record counts and failures here.

**Stage 1 evidence so far:** The new compile-time unpaired-append assertion
failed against the inherited design. After flattening, focused feature set,
track, bundle, and concept executables passed 11, 13, 20, and 8 cases. The
fresh full CTest passed 122/122, and 15 changed public headers compiled
individually with `-Wall -Wextra -Wconversion -Werror`. The generated
`slam-primitives_py` target built, its import CTest passed, and the direct
Python track/frame high-ID round-trip script passed.

## Stage 2 — Repair the reviewed data and graph defects

- [x] Add red tests for camera and image-observation covariance matrices:
  large valid PSD, singular PSD, small-scale valid PSD, asymmetric entries,
  non-finite entries, and indefinite `diag(1e20, -1)`.
- [x] Use one compact shared covariance validator for 2x2 and 3x3 values.
  Validate finite values, pair-local symmetry, diagonal nonnegativity,
  zero-variance/off-diagonal consistency, and a scale-independent PSD check
  after diagonal equilibration. Preserve current public exception types.
- [x] Add red covisibility tests for duplicate feature IDs in one frame,
  duplicate live frame ID, ring eviction, reverse lookup after eviction,
  and cleanup after multiple evictions.
- [x] Fix reverse-index insertion and frame-position maintenance; reject
  duplicate live frames without corrupting state. Keep existing query order
  and cleanup semantics where they are observable.
- [x] Run focused covariance and graph tests, full slam-primitives CTest,
  standalone header checks, an installed-package consumer, and available
  generated Python binding/import tests. Record exact evidence here.

**Stage 2 evidence so far:** Both mixed-scale negative-variance tests failed
before the validator change, as did the reverse-index duplicate-slot and
duplicate-live-frame tests. The fixed camera, observation, and graph test
executables pass 8, 12, and 18 cases. Fresh full CTest passed 122/122;
the installed candidate consumer built and ran. The generated Python import
CTest and direct high-ID/frame round-trip script also passed.

## Stage 3 — Migrate frontend and pyramidal KLT consumers

- [x] Inventory the main-checkout call sites in `nav-frontend-cpp` and
  `pyramidal-klt-for-space-nav` for `SetID`, `FrameID`, typed track IDs,
  Eigen ID vectors, `-1` frame sentinels, wrapper declarations, Python/MATLAB
  callers, and ROS messages/conversions. Limit edits to affected paths.
  Inventory covered native core/pipeline, wrapper interfaces and callers,
  relevant Catch2 cases, three ROS messages, conversion helpers, lifecycle
  node, and launch tests. KLT was clean before edits; frontend's 40 dirty
  paths were recorded before edits.
- [x] In nav-frontend-cpp, migrate native track/frame calls to
  `CFeatureTrackID`/`CFrameID`; retain generic `SetID` only for sets. Expose
  exact `uint64` track-ID vectors and explicit `uint32` frame APIs in the
  binding layer. Add a separate automatic-step entry point and explicit
  presence for absent frames. Update its Python/MATLAB callers and focused
  tests without altering tracking outcomes. Fresh candidate native CTest
  passed 36/36 (baseline 35/35), Jazzy passed 5/5, generated Python import
  passed, and a direct Python `uint64` vector (`2^53+1`, `uint64` max) plus
  `uint32` max frame round trip passed. The new native facade case checks
  automatic frame zero, explicit maximum frame, overflow, and absent last frame.
- [x] In pyramidal KLT, migrate the native tracker, bindings, and ROS bridge
  to the same domains. Widen `TrackedFeature2D.id` to `uint64` and frame
  fields to `uint32`, adding a presence field wherever absence is possible.
  Remove narrowing through double/int32 and test IDs above `2^53`, frame
  maximum, and automatic-step behavior. Keep lost IDs and lost indices distinct.
  Fresh candidate native CTest passed 130/130; Jazzy built four packages and
  passed 17/17 (baseline 16/16). The conversion test covers `2^53+1`,
  `uint64` max, `uint32` max, and absence. Generated Python import and exact
  high-ID/frame round trip passed. Native codegen tests cover automatic frame
  zero/increment and exhaustion at `uint32` max.
- [x] Build and test both native repositories against the candidate
  slam-primitives install. Run their Jazzy overlays and behavior tests.
  Compare feature/track counts, frame pairing, retirement, covisibility, and
  ROS conversion values with prechange scenarios; log exact changes here.
  Both native and ROS suites retain all prechange passing scenarios. Frontend
  has one added native case; pyramidal KLT has one added ROS conversion case.
  The existing tests cover feature/track counts, frame pairing, retirement,
  covisibility, and service conversion; the new exact-value assertions cover
  widened IDs and optional frame wire values.
- [x] Build and test `space-nav-loop-closures` against the same candidate;
  edit it only if a failing consumer check identifies an incompatibility.
  Its native tree was reconfigured against the final candidate install and
  passed 126/126 CTests without source edits. Its Jazzy overlay rebuilt three
  packages against the final candidate and passed 9/9 tests. No source edit
  was required.

## Stage 4 — Integrate native triangulation and backend

- [x] Record a file-level manifest and content hashes for the 22 pre-existing
  untracked GTSAM geometry/test/benchmark files in each approved copy. Preserve
  the known copy-specific differences: source formatting/refactors and the
  benchmark profiling API. Do not overwrite one copy wholesale with the other.
  The immutable `/tmp/gtsam-geometry-pretask-20260918/{backend,native}.sha256`
  manifests contain all 22 exact paths and hashes. Their manifest SHA-256s
  are `182673d434e547336be2ce1ba9d39e3ab1afa3d90230da771339a8ee4f3b4b5d`
  and `91d372b2ef31ee27a2efe0cb7f3633761142209290aa1c6a188d3704077edaf5`.
  Five paths differ across copies. The backend copy's original 22 files are
  also saved under `/tmp/gtsam-geometry-pretask-20260918/backend-files` for
  exact restoration after integration testing.

**Backend-copy build discovery:** After wiring the geometry sources, the
pre-existing backend benchmark reached a second failure: it called removed
`CScopedProfilingRegion`. Its saved original remains intact; the temporary
integration copy now uses the available Callgrind and CPU profiler regions,
matching the native copy's intended profiling behavior. The original
benchmark bytes will be restored after backend verification.

**Backend numeric test discovery:** The root backend build succeeded, but
two graph-estimator tests failed because its nested GTSAM
`RelativePositionFactor` omitted the measured displacement from its residual.
The dedicated native worktree already contains that correction. The nested
factor's original SHA-256 is
`34fab4de50ed83aad8a0a51a396656d8d539d28e77bb1fac0fefda5a7bacdb5a`
and is saved at `/tmp/gtsam-geometry-pretask-20260918/backend-RelativePositionFactor.h`.
Apply the same residual correction transiently for backend integration,
then restore its exact original bytes with the other backend-copy edits.
- [x] Update the backend nested GTSAM copy first. Migrate its triangulation
  implementation and four geometry tests to `CFrameID` and `getFrameID()`.
  Wire `src/geometry` and `tests/geometry` into parent CMake, and declare/link
  slam-primitives for the library, tests, and benchmark. Build the complete
  copy and run all registered tests, including the newly registered geometry
  cases. Check numeric triangulation results and estimates, not only compile.
  The complete build, including `benchmarkTriangulationMethods`, succeeded.
  CTest passed 137/137 (baseline 114/114); 20 focused triangulation and
  LOSTU numerical tests also passed separately. The full suite took 487.91 s,
  including the existing long time-varying-attitude simulation.
- [x] Apply the same semantic changes to the dedicated native-triangulation
  GTSAM worktree while retaining its local source differences. Build the
  complete worktree, run its full CTest suite and geometry tests, and compare
  triangulation outcomes with the backend copy. Its complete build succeeded;
  the full CTest suite passed 274/274 (baseline 251/251), including 20 focused
  triangulation/LOSTU tests. Both copies' deterministic 32-track synthetic
  benchmarks accepted 32/32 with zero failures for each method and reported
  exactly the same position and reprojection RMSE values: DLT
  `0.01246858916`/`1.288959664`, LOST `0.01245602224`/`1.288963914`, and
  LOSTU `0.01270922906`/`1.289119784`. Timings differ between build/run
  environments and are not treated as a behavioral equality claim.
- [x] Build/test `nav-backend-worktrees/major-implement-navbackend-cpp`
  against the integrated nested GTSAM and candidate slam-primitives; repair
  only concrete consumer incompatibilities. Check observation/frame mapping,
  triangulation estimates, and pipeline results where tests exercise them.
  Its complete build succeeded against the candidate and integrated GTSAM.
  Two first-run graph-estimator cases failed with the nested copy's old
  relative-position residual; both passed after the narrow temporary fix,
  and final root CTest passed 71/71. Mapping, graph-estimator, observation,
  frame, and pipeline cases are included. This evidence applies to the
  temporary integrated nested copy; restoration remains required.
- [x] After backend verification, restore **only this task's changes** in the
  backend nested GTSAM copy to its exact pretask state, retaining all 22
  original untracked files and any original divergent contents. Recheck the
  manifest/hashes of those pre-existing files. The dedicated native GTSAM
  worktree retains the reviewed integration. The restored backend manifest
  matches its pretask SHA-256
  `182673d434e547336be2ce1ba9d39e3ab1afa3d90230da771339a8ee4f3b4b5d`
  across all 22 files; the factor header matches its saved pretask hash.
  `git status --short` again shows only the original three untracked geometry
  directory/benchmark entries and no tracked changes in that nested copy.
  The successful backend build/test evidence is from the temporary integrated
  copy; the restored source still needs the reviewed native GTSAM integration
  merged or pinned before it can rebuild independently.

## Stage 5 — Regression gates and working-tree handoff

- [x] Re-run final native and ROS builds/tests for every functional repository
  in Stage 0: slam-primitives, nav-frontend-cpp, pyramidal KLT, loop closures,
  both GTSAM copies during their respective integration states, and backend.
  Record command, revision/tree state, result/count, and any limitation.
  Intentional public API changes may update tests; preserved scenarios and
  numeric/ROS outcomes must continue to work in practice. The commands used
  fresh out-of-tree CMake configure/build/`ctest --output-on-failure` trees,
  Jazzy `colcon build`/`colcon test` overlays, generated-binding builds/import
  checks, and an installed C++ consumer. Every result below is from a dirty
  working tree at the listed HEAD, not a commit of this migration.

  | Repository (HEAD) | Final checks | State and limit |
  |---|---|---|
  | slam-primitives (`5e54f81a202b`) | Native 122/122; generated Python 2/2; final Jazzy overlay built 2 packages with 0 registered tests | Candidate working tree, including Prototype-A files; ROS message build has no runtime test. |
  | nav-frontend-cpp (`5dbc6e7967df`) | Native 36/36; Jazzy 5/5; generated Python import and exact high-ID/frame check | Dirty main checkout includes pre-existing frontend work. |
  | pyramidal-klt-for-space-nav (`c714e1f1e1b0`) | Native 130/130; Jazzy 17/17; generated Python import and exact high-ID/frame check | Main checkout was clean before this task. |
  | space-nav-loop-closures (`68247407568c`) | Native 126/126; Jazzy 9/9 | Consumer rebuilt against candidate install; no task source edits. |
  | backend nested GTSAM (`2939a89583b7`) | Temporarily integrated full build and 137/137; geometry 20/20 | Exactly restored afterward to its pretask tracked and 22-file untracked state. |
  | dedicated native GTSAM worktree (`7b611926e98a`) | Complete build and 274/274; geometry 20/20; matching deterministic DLT/LOST/LOSTU numerical outcomes | Reviewed integration remains in its dirty worktree. |
  | nav-backend worktree (`de173c5ca21e`) | Complete build and 71/71 after narrow transient nested-factor correction | Tested integrated nested GTSAM state; restored nested source requires later native integration before independent rebuild. |
- [x] Recheck an installed external slam-primitives consumer, self-contained
  public headers, generated Python binding high-ID/frame round trips, and
  available MATLAB wrapper generation. Do not claim MATLAB MEX/runtime or ROS
  behavior from a build-only gate. The final installed external C++ consumer
  configured, built, and ran; all 15 changed public headers compiled alone
  with C++20 and `-Wall -Wextra -Wconversion -Werror`; the final generated
  slam-primitives Python binding CTests passed 2/2, including a `2^40` track
  ID and `uint32` maximum frame round trip. Both frontend generated Python
  imports and direct `2^53+1`/`uint64` maximum track-vector and `uint32`
  maximum frame checks passed. Direct MATLAB interface generation succeeded
  for all three changed wrapper interfaces; MATLAB MEX/runtime was not run.
- [x] Update README, wrapper docs, ROS docs, and the older plans' supersession
  notes to match the final contracts. Rebase the cleanup performance plan's
  signatures/assumptions while leaving its optimization checkboxes open.
  README, slam-primitives wrapper/ROS docs, frontend wrapper docs, and KLT
  main/ROS docs describe the typed IDs, unsigned frames, and presence rules.
  The two older plans carry supersession notes; the cleanup plan uses the
  migrated types and keeps every performance task open.
- [x] For each repository, run `git diff --check`; scan added lines for
  machine-local paths, conflict markers, stale ID names, and narrowing casts.
  Review task-path working-tree diffs against a literal allowlist and verify
  every index remains untouched. Preserve `CONTEXT.md` and unrelated dirty
  work. The user expressly requested no staging for review and no commit.
  `git diff --check` and `git diff --cached --check` passed in all seven
  repository roots; each index has zero task or unrelated staged paths.
  Source/test task-path scans found no machine-local paths, conflict markers,
  stale `CFrameId`/`CFeatureTrackId`, general `fromLegacy(SetID)`, or
  ID-to-double narrowing. Newly untracked task files also passed a trailing
  whitespace/conflict-marker scan. The absolute `/tmp` paths above document
  disposable verification artifacts, not tracked build configuration.
- [x] Finish with a concise per-repository change and test report, exact
  remaining limitations, and a reviewable working-tree handoff. No staging,
  commit, pin change, push, or PR without a new user request. The report is
  based on the verified counts above. Remaining limits: slam-primitives has
  no registered ROS runtime tests; direct MATLAB wrapper generation passed,
  but MATLAB MEX/runtime did not run; the backend nested GTSAM source was
  restored after its passing integrated test and needs the dedicated native
  worktree integration before an independent rebuild. All seven indexes
  remain untouched, and no commit, pin, push, or PR was created.

**Final restoration audit:** `sha256sum -c` passes for all 22 original
backend-copy untracked files, and its original relative-position factor header
still has SHA-256
`34fab4de50ed83aad8a0a51a396656d8d539d28e77bb1fac0fefda5a7bacdb5a`.
The native worktree intentionally differs from its pretask manifest in eight
paths: two geometry implementations, four geometry tests, the geometry-test
CMake file, and the triangulation benchmark. These are the typed-frame and
dependency integration changes; its other 14 untracked files retain their
original content. The backend and native manifests are copy-specific and
must be checked in their own directories.

**Completion gate:** The track's pair invariant cannot be bypassed through its
public API or a bundle reference; set/track/frame domains remain distinct;
covariance and reverse-index regressions pass; all prechange functional
scenarios continue to pass after intentional interface migration; integrated
GTSAM/backend builds are green; and the backend GTSAM copy is restored exactly
as specified.

## 2026-09-28 — Version checkpoints and next consolidation batch

### Goal and authorization

Record retrospective local version tags for the already committed work, then
review and stage the complete typed-ID/track/Prototype-A migration against
`1bb80dee38a2eb7f08fa46c29e8fd8811321afdd`. The user's new request authorizes
staging this batch and creating local tags; it supersedes the historical
no-staging instruction above for this handoff. Do not commit, push, update
dependency pins, or stage consumer repositories. Keep `CONTEXT.md` unstaged.
Stop and report a substantive issue rather than attempting speculative fixes.

### Stage 6 — Retrospective committed milestones

- [x] Confirm the previous header-path batch is committed, inspect existing
  tags, and verify the index starts empty. Existing versions are `v0.1.0`
  and `v0.2.0`; the repository uses annotated SSH-signed tags.
- [x] Add and verify local `v0.3.0` at
  `5e54f81a202b2163317dfe7472804ae2544c25e0`: the complete legacy-ID checkpoint
  with header-only logging, snapshot integration, and build/wrapper/ROS
  modernization, including the wrapper search-path correction.
- [x] Add and verify local `v0.4.0` at
  `1bb80dee38a2eb7f08fa46c29e8fd8811321afdd`: the breaking public
  `<slam-primitives/...>` header and install-layout migration.
- [x] Check Git-derived version metadata after adding the tags. These are
  retrospective source milestones, not ROS binary releases; do not rewrite
  manifests in this migration batch. A later release must synchronize them.
  Leave the uncommitted migration untagged; `v0.5.0` is a possible next
  milestone only after its commit and coordinated consumer integration.

### Stage 7 — Review and stage the migration

- [x] Review the independent set/track design, distinct set/track/frame IDs,
  checked conversion boundaries, bundle assignment/slot invariants,
  covisibility eviction/cleanup, and covariance validation regressions.
- [x] Review calibration, camera view, image observation, and flat track batch
  contracts, including pose conventions, uncertainty, ordering, and borrowed
  span lifetimes. Include the Prototype-A headers and tests in this batch.
- [x] Review the native examples, generated-binding interfaces/facades,
  unsigned ROS wire fields, README, wrapper/ROS docs, superseded plans, and
  cleanup-plan signature updates. Leave performance tasks open.
- [x] Run whitespace, conflict-marker, stale-name, machine-path, and narrowing
  checks over tracked diffs and newly added files. Check file-level/public API
  documentation and self-contained public headers.
- [x] Stage exactly the 41 migration paths by an explicit allowlist: the 27
  tracked task paths other than `CONTEXT.md`, and all 14 reviewed untracked
  migration headers, tests, and development plans. Inspect the complete
  staged diff and verify that no build artifacts or consumer changes enter it.

### Stage 8 — Verify the staged handoff

- [x] Export the exact index to a disposable source tree; configure and build
  with C++20, portable CPU settings, native tests, examples, programs, and
  generated Python bindings enabled. Run the full registered CTest suite,
  including Python import and exact high-ID/frame round trips.
- [x] Install the exported candidate, compile every installed public header
  independently with warnings as errors, and build/run a disposable installed
  consumer exercising distinct IDs and the new observation/camera/batch API.
- [x] Build/test the staged ROS overlay with Jazzy in disposable directories.
  Report its registered test count and distinguish message-build evidence
  from ROS runtime behavior. Do not claim MATLAB MEX/runtime validation.
- [x] Refresh the actual consumer source states and record which migrations
  must accompany this commit. Preserve the restored backend GTSAM copy and
  identify its remaining integration dependency explicitly.
- [x] Record commands, results, the final staged path count, and remaining
  limitations here. Recheck the final index after documentation updates and
  provide a proposed commit title/body for the user's review.

### September 28 review evidence

The reviewed batch has no identified consolidation blocker. It contains 41
paths: 15 public native/facade headers (seven newly added), one gtwrap
interface, two ROS message schemas, twelve C++/Python test or fixture paths,
three examples, the root binding-test registration, README, ROS/wrapper docs,
and four development plans. `CONTEXT.md` is the sole unstaged path. The
cleanup performance work remains open. Today's source changes were limited
to recording this review; the implemented migration was already present.

- Signed annotated tags `v0.3.0` and `v0.4.0` point to the exact commits listed
  above. `git verify-tag v0.3.0 v0.4.0` accepts both signatures. They are local
  only. Metadata-only CMake reports `0.4.0+g1bb80de.dirty` for the current
  checkout; no source `VERSION` or ROS manifest was rewritten.
- Exact index tree `84df46a3f39170d69f1c2e7f544c767e98380a0f` was exported with
  `git checkout-index --all --prefix=...` to
  `/tmp/slam-primitives-next-batch-20260928-lo4c0bh3/source`. Later plan-only
  evidence edits change the final index tree; all tested code and build inputs
  retain their exported hashes.
- Fresh Ninja configure used `RelWithDebInfo`, `ENABLE_TESTS=ON`,
  `ENABLE_FETCH_CATCH2=OFF`, `slam-primitives_ENABLE_CUDA=OFF`,
  `ENABLE_OPENGL=OFF`, `ENABLE_TBB=OFF`, `CPU_ENABLE_NATIVE_TUNING=OFF`,
  `GTWRAP_SYNC_TO_MASTER=OFF`, and the programs, examples, and Python wrapper
  options enabled. `cmake --build <build> --parallel 4` succeeded;
  `ctest --test-dir <build> --output-on-failure` passed **124/124**:
  **122 native** and **2 generated Python** tests. Compilation emitted no
  warning/error diagnostics. Configure used the documented `0.0.0` fallback
  because an index export contains neither `.git` nor a generated `VERSION`.
- `cmake --install <build>` succeeded. Every one of the **22 installed public
  headers** compiled alone with C++20 and
  `-Wall -Wextra -Wconversion -Werror`. A disposable external `find_package`
  consumer configured, built, and ran with generic and track bundles, track ID
  `2^40`, frame `2^32-1`, calibration, camera view, observation, and flat batch.
- Jazzy `colcon build`, `colcon test`, and `colcon test-result --all` used the
  exported `source/ros2`, disposable build/install directories, and a separate
  `--log-base`. Both packages built; results were **0 registered tests**.
  A generated-message Python probe checked schema widths and exact assignments
  of track `2^64-1` and frame `2^32-1`. This is message construction evidence,
  not ROS node, transport, or subscriber behavior. Nonfatal export diagnostics
  were the version fallback, an unused native-tuning option in the interfaces
  package, and setuptools' inability to list Git files in the Git-free export.
- Complete staged source, tests, interfaces, and documentation were reviewed.
  Whitespace, added machine-local paths, conflict markers, stale native ID or
  concept names, and the removed broad `fromLegacy(SetID)` conversion checks
  passed. Historical plans retain their explicitly superseded contracts and
  counts. New headers document public contracts and lifetime; today's plan
  appendix separates completed staging checks from pending consumer integration.
- Consumer branches, HEADs, current use of the typed contracts, and staged
  path lists were refreshed read-only. No consumer index or source was changed
  in this consolidation. Today's check did **not** rerun the downstream test
  matrix or MATLAB wrapper generation/MEX/runtime; historical results remain
  scoped to their recorded integration states.

| Concurrent consumer | Current HEAD | Required integration |
|---|---|---|
| `nav-frontend-cpp` main checkout | `ae8e73ccaded` | Existing dirty core/KLT/facade migration must accompany this API; use `CFrameID`, `CFeatureTrackID`, exact `uint64` vectors, and explicit frame presence. Regenerate bindings and rebuild ROS. |
| `pyramidal-klt-for-space-nav` main checkout | `1d7045425807` | Integrate existing dirty tracker/pipeline/facade changes together with `uint64` tracked-feature messages and presence-bearing `uint32` frame fields, then regenerate bindings/messages and test nodes. |
| `space-nav-loop-closures` main checkout | `7be640adef82` | Consume the new camera/calibration headers and migrated install; rebuild/test. The earlier consumer gate required no semantic source change. |
| Approved native-triangulation GTSAM worktree | `7b611926e98a` | Integrate its retained `CFrameID`/`getFrameID()` geometry and CMake package/link/export changes before backend dependency integration. |
| Approved native nav-backend worktree | `de173c5ca21e` | Integrate its migrated observation/batch consumers with the native GTSAM changes. Nested GTSAM remains at `2939a89583b7`, with pre-existing untracked geometry still using `CFrameId`/`frameId()` and no parent geometry dependency wiring. |

The backend restoration is a known pending integration requirement, not a
regression introduced by this staged batch. Its historical **71/71** result
applies to temporary integration and cannot establish an independent build
from today's restored nested source. Current consumer staged path counts are
3, 10, 30, 0, and 3 respectively; these existing indexes were left untouched.
All verification logs, installed files, probes, and the explicit staging
allowlist are under the disposable review directory above.

**Suggested commit title:**
`[MAJOR] Separate feature-track identity and enforce observation invariants`

**Suggested commit description:**

- Replace track/set runtime inheritance with independent value types and a
  bundle-storage concept; preserve generic `SetID` and distinct track IDs.
- Use checked `CFrameID` values, stable typed bundle identities, and exact
  64-bit track values through native, binding, and ROS boundaries.
- Add validated camera/calibration/observation types and owning flat batches;
  fix covariance scaling and covisibility reverse-slot maintenance.
- Update examples, API/ROS/wrapper documentation, and regression tests. This
  intentionally breaks legacy raw-ID, inherited track-mutation, and ROS wire
  contracts; integrate the listed consumers together.
- Validate the exported index with 124/124 CTests, 22 standalone headers,
  installed consumption, and a Jazzy message build/probe; downstream and
  MATLAB runtime limitations are recorded above.

### Concurrent consumer integration checklist

These are integration dependencies, not authorization to stage or commit in
other repositories. Historical Stage 5 test counts above describe the tested
September 18 states; they do not prove today's unintegrated source states.

- [ ] Integrate `nav-frontend-cpp` native track/frame consumers and facade
  signatures together; retain exact `uint64` track vectors and explicit frame
  presence. Rebuild generated bindings and ROS consumers against the candidate.
- [ ] Integrate `pyramidal-klt-for-space-nav` native tracker/facade, binding
  signatures, and ROS `uint64` track / presence-bearing `uint32` frame fields
  together. Regenerate messages and bindings before dependent node tests.
- [ ] Rebuild `space-nav-loop-closures` against the migrated install; its
  camera/calibration use depends on the Prototype-A headers. Edit semantic
  consumers only if the build/tests expose an incompatibility.
- [ ] Integrate the approved `gtsam_spaceNav` native-triangulation worktree's
  typed-frame geometry and CMake dependency/export changes before updating the
  backend's nested GTSAM dependency. Preserve copy-specific geometry contents.
- [ ] Integrate the approved native `nav-backend` worktree with that GTSAM
  version and the migrated observations/batches. Its earlier 71/71 result
  applies to the temporary integrated nested copy; the restored source still
  needs integration before an independent rebuild.
- [ ] Rebuild all ROS consumers of `slam_primitives_interfaces` together with
  the changed message schema. Complete any immutable dependency pins and
  release metadata synchronization in a separately authorized release step.

## 2026-09-30 — Draft PR handoff to develop

- [x] Verify the committed library revision and the pushed feature branch.
  HEAD and GitHub both identify `b4d1b4eafa2040d32a598bac817008891e378ff5`.
  The PR includes two commits relative to the merge base: public header paths
  and typed track/frame plus the reorganized camera/observation data core.
- [x] Import the missing `.github/pull_request_template.md` from the C++ donor.
  Its four sections match the template in the sibling navigation repositories.
  Keep this imported file uncommitted; no new commit or staging was requested.
- [x] Write the description using the no-ai-slop skill and the current Git-log
  title style. Cover the complete branch diff and exact validation limits.
- [x] Verify the committed source in a fresh exported tree. Configure/build and
  CTest pass 124/124 (122 native, two generated Python); install and the actual
  installed-package example pass; all 18 headers in the reorganized install
  compile independently with C++20 and warnings as errors. Jazzy builds two
  packages, registers zero tests, and preserves maximum-width message IDs.
  Logs and exact PR text are in `/tmp/slam-primitives-pr-20260930-xzsnuxzd`.
- [x] Check the branch diff for whitespace and merge it with `develop` through
  a read-only merge-tree check. No conflict is reported. Preserve all local
  plans, consumer edits, and the index; do not publish tags or merge the PR.
- [x] Open and verify draft [PR #3](https://github.com/PeterCalifano/slam-primitives/pull/3)
  from `feature/extend-visual-features-support` to `develop` with title
  `[MAJOR] Add typed track/frame IDs and validated visual observations`.
  GitHub confirms draft/open status, the expected base/head, exact commit, and
  the uploaded template-based body. Existing feature commits were already
  pushed; this action created only the PR.

The library PR is ready for review. The latest consumer propagation and its
remaining acceptance/dependency-pin work are recorded separately in
[the September 30 report](2026-09-30_header_reorganization_consumer_propagation.md).
The new live-track covariance model and cleanup optimization remain future
batches. These pending consumer/future tasks were not marked complete here.

## 2026-09-30 — Signed v0.5.0 tag

- [x] User approved `v0.5.0` and requested an annotation with `-` bullets,
  blank lines between points, and a signature.
- [x] Prepare the exact annotation in the disposable PR review directory as
  `v0.5.0-tag-message.txt`.
- [x] Apply the user's clarification that merging is not required first.
  This supersedes the earlier proposed future merge-commit target: tag the
  committed feature revision `b4d1b4eafa2040d32a598bac817008891e378ff5`.
- [x] Create the annotated tag with explicit `git tag -s`. `git verify-tag
  v0.5.0` accepts the SSH signature, the peeled target matches the exact
  feature commit, and the annotation matches the prepared message including
  blank lines between bullets.
- [x] Check metadata-only CMake: the Git-derived core version is now `0.5.0`.
  Source files and the index remain untouched; the tag is local and was not
  pushed. PR #3 remains open and draft.

The approved signed tag is complete at the current feature commit. Validation
and the exact annotation are saved in the disposable PR review directory.

### Tag publication and CI follow-up

- [x] Complete the user's attempted tag publication after the SSH connection
  failed. Push only the missing `v0.3.0`, `v0.4.0`, and `v0.5.0` refs atomically
  over HTTPS; preserve the configured SSH origin and all existing remote tags.
- [x] Verify GitHub's tag objects match the locally verified signed objects.
  The remote `v0.5.0` object is
  `47a043b1d5795b1be31295672767cf16f7496a09`, targeting the approved feature
  commit `b4d1b4eafa2040d32a598bac817008891e378ff5`.
- [x] Recheck draft PR #3 and inspect the new tag-triggered CI failure.
  Its original Linux, documentation, and ROS overlay checks passed, but
  [the v0.5.0 overlay run](https://github.com/PeterCalifano/slam-primitives/actions/runs/36702125257)
  fails before the build: metadata synchronization changes both ROS manifest
  versions from committed `0.2.0` to Git-derived `0.5.0`, then the workflow's
  clean-diff gate exits with status 1.
- [x] Pause and report the ROS release-metadata failure before changing code.
  The user then authorized fixing both versions and creating the corrective
  commit, with `(Codex)` appended to its title.
- [x] Synchronize both ROS manifests to `0.5.0` using the project-owned helper.
  The reviewed source diff changes only the two version elements.
- [x] Run the metadata tests: 9/9 pass. Reproduce the CI
  synchronization/clean-diff gate with the corrected manifests in a disposable
  checkout and verify explicit `0.5.0` check mode: both pass. Evidence is in
  `/tmp/slam-primitives-ros-version-fix-20260930-yabvvnfp`.
- [x] Create signed commit `a3292c41bbaac67733e4793cf6c97757b947f4eb`,
  `Sync ROS package versions to 0.5.0 (Codex)`, containing only the two
  manifests. `git verify-commit` accepts its SSH signature. Push it over HTTPS
  to the existing PR branch, without changing any published tag.
- [x] Check the corrective revision's CI results. GitHub confirms PR #3 at
  `a3292c41bbaac67733e4793cf6c97757b947f4eb`; Linux build/test/install
  ([run](https://github.com/PeterCalifano/slam-primitives/actions/runs/36702610237)),
  ROS overlay including the metadata gate
  ([run](https://github.com/PeterCalifano/slam-primitives/actions/runs/36702610252)),
  and documentation
  ([run](https://github.com/PeterCalifano/slam-primitives/actions/runs/36702610236))
  all pass. Preserve the published `v0.5.0` tag at its approved commit; any new
  release tag remains a separate decision.

The corrective commit fixes the PR branch; the published `v0.5.0` tag still
identifies the preceding revision and its historical CI failure remains.

PR #3 remains open and draft. The index is empty. The imported PR template and
local plans remain uncommitted; consumer acceptance and dependency-pin work
remain as recorded in the separate propagation report.
