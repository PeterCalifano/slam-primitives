# Prototype-A Data Core Consolidation Plan

> **Superseded for implementation (2026-09-18):** The active
> [feature-track rework and consumer migration plan](2026-09-18_feature_track_rework_and_consumer_migration_plan.md)
> replaces the inherited track/set design and coordinates downstream consumers.
> The evidence below records the completed historical consolidation checkpoint.

> **For agentic workers:** Use the staged checklist below. Preserve the existing index and do not commit, tag, or push without an explicit request.

**Goal:** Consolidate the six remaining Prototype-A camera, image-observation, and flat-track-batch files with the staged ID-domain migration into one validated, reviewable handoff.

**Architecture:** Keep `SetID` for generic feature sets, `CFeatureTrackID` for tracks, and `CFrameID` for frames. The four Prototype-A headers consume those strong IDs directly. Camera calibration and views own validated geometry, image observations own pixel covariance, and the flat batch owns copied observations grouped by strong track ID. No new native-to-wrapper or ROS conversion API is introduced by this consolidation.

**Inputs:** [ID domains and frame ID migration plan](2026-09-17_id_domains_and_frame_id_migration_plan.md), the existing staged patch, the six untracked Prototype-A files, and the user's direction to merge them. The migration plan's earlier exclusion of these six files is historical and superseded by this plan.

**Scope:** Four headers: `src/slam_primitives/types/CPinholeCameraCalibration.h`, `src/slam_primitives/types/CCameraView.h`, `src/slam_primitives/feature_sets/CImagePointObservation.h`, and `src/slam_primitives/feature_sets/CFeatureTrackBatch.h`; two Catch2 files: `tests/test_types/test_CameraGeometryTypes.cpp` and `tests/test_feature_sets/test_ObservationBatch.cpp`; plus the README and plan/context notes needed to describe the combined contract. Preserve all 32 already staged migration files. Leave commits and downstream consumer pin changes to the user.

## Stage 0 — Freeze the boundary

- [x] Record the live branch, index, unstaged, and untracked inventory before consolidation: 32 migration files staged, `CONTEXT.md` modified and unstaged, and exactly the six Prototype-A files untracked.
- [x] Read all six Prototype-A files and compare their ID types and API ownership with the staged migration. The four headers already consume `CFrameID` and `CFeatureTrackID`; they do not introduce a second set or track identity.
- [x] Run a fresh current-tree baseline for the two Prototype-A Catch2 targets and full CTest; record results before staging.

**Baseline evidence (2026-09-17):** The two Prototype-A test targets built; their 17 focused CTests passed 17/17. The current checkout's complete ROS-free CTest suite passed 115/115. The six untracked input files were hashed before edits; the live index remained the 32-file migration patch.

## Stage 1 — Consolidate public contracts and documentation

- [x] Review the four headers for self-contained includes, file-level and public API Doxygen, explicit absence/invalid-input contracts, ownership of returned spans/references, warning cleanliness, and correct strong-ID use. Make only evidence-backed corrections, with a failing focused regression first if behavior must change.
- [x] Review the two Catch2 files for camera validation, observation covariance, track/frame ordering, empty and missing cases, and high-value ID behavior. Keep their tests next to the affected modules.
- [x] Update `README.md` with the camera, observation, and flat-batch roles and the separation between generic set, track, and frame IDs. Add a supersession note to the migration plan explaining that this follow-up includes the six previously excluded files.

**Stage 1 evidence:** The Prototype-A tests cover nominal and invalid calibration/view geometry, optional and high-magnitude covariance, image-observation covariance, flat offsets, duplicate or unordered IDs/frames, empty batches, and missing lookups. A focused new regression showed that a large focal value could let a noncanonical homogeneous row pass; it failed against the original header and passed after the structural tolerance was made independent of unrelated intrinsic coefficients. The accepted roundoff case still canonicalizes to zero. The batch documentation now states when borrowed spans become invalid. The disposable installed consumer in Stage 2 will exercise high-value IDs across the new types.

## Stage 2 — Validate the combined staged patch

- [x] Stage only the six Prototype-A files and the reviewed documentation or regression changes, preserving the existing 32-file index.
- [x] In a fresh checkout containing only the staged patch, configure and build the ROS-free C++20 library, run all Catch2 CTests, and compile every new/changed public header by itself with `-Wall -Wextra -Wconversion -Werror`.
- [x] Install from that checkout and compile/run a disposable external `find_package(slam-primitives CONFIG REQUIRED)` consumer using calibration, a camera view, an image observation, a flat batch, `CFeatureTrackID`, and a frame above the signed legacy range.
- [x] Rebuild and run the generated Python binding ID tests, and rebuild the Jazzy ROS overlay schema to confirm the existing 64-bit track and 32-bit frame fields. Record any unavailable runtime gate precisely; MATLAB MEX/runtime is not required for these native-only additions.

**Stage 2 evidence:** A fresh worktree containing the 39-file staged patch configured and built with native tuning disabled; CTest passed 116/116. All 14 new/changed public headers compiled independently under C++20 with `-Wall -Wextra -Wconversion -Werror`. Installation included all four Prototype-A headers. A disposable external CMake consumer built and ran using a generic `SetID`, track ID `2^40`, frame ID `2^32-1`, calibration, camera view, pixel observation, flat batch, and track bundle. Generated Python import and high-ID/frame round-trip CTests passed 2/2. The Jazzy overlay built both packages; `colcon test-result` reported zero registered tests. The overlay build emitted a nonfatal unused `CPU_ENABLE_NATIVE_TUNING` warning in the interfaces package and a colcon Git-file-list diagnostic in the disposable worktree. Doxygen built with no warning or error lines in its captured output.

## Stage 3 — Review and handoff

- [x] Run `git diff --check` and `git diff --cached --check`; scan staged added lines for machine-local paths, conflict markers, stale donor identifiers, and stale ID claims.
- [x] Inspect the complete staged index, confirm `CONTEXT.md` is unstaged and no unrelated files entered the index, record exact test results here, and hand off without committing.

**Handoff inventory:** The index contains 39 reviewed files: the 32-file ID migration, four Prototype-A headers, two focused Catch2 files, and this consolidation plan. `README.md` and the migration plan now describe the combined contract; the previous migration-only exclusion and file count are labeled historical. `CONTEXT.md` is the sole unstaged file, and no untracked files remain. Both whitespace checks passed. Staged added-line scans found no machine-local paths, conflict markers, stale donor identifiers, or old ID-domain claims. The new public files have file-level and public API Doxygen, and the batch span lifetime is documented. No commit, tag, or push was made.

**Gate:** The combined staged source and tests build as an installed package, ID domains remain distinct, and all required validation passes or has an exact scoped limitation.
