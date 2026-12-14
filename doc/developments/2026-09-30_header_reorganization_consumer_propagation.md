# Header reorganization: consumer propagation

Date: 2026-09-30
Library commit: `b4d1b4e` — Separate feature tracks from sets and add typed track/frame IDs
Status: header propagation completed; consumer acceptance remains partial.

## Goal and scope

Propagate the reorganized public headers and `feature_track_snapshot.h` rename
to main consumer repositories and registered worktrees. Preserve each existing
index, dirty source, generated tracker ABI and nested dependency checkout.
Covariance implementation is a separate future batch described in
[the covariance model plan](2026-09-30_feature_track_covariance_model_plan.md).

The user committed the library after the rename. Consumer edits and both new
documents remain unstaged. No consumer commit, dependency-pin change, push or
nested-repository edit was performed here.

## Completed checklist

- [x] Scan main repositories under the development workspace and their
  registered worktrees; exclude submodules and nested vendor trees.
- [x] Preserve current status, index entries and changed-file contents before
  propagation; verify the edits themselves do not change any consumer index.
  Record later concurrent index changes separately.
- [x] Replace split identifier/location headers with `types/identifiers.h` and
  `types/feature_types.h`; move camera includes to `camera/`.
- [x] Replace the snapshot include with `feature_sets/feature_track_snapshot.h`.
- [x] Normalize legacy `slam_primitives/` include prefixes to `slam-primitives/`
  in the two phase-D frontend worktrees.
- [x] Use explicit track/frame IDs in legacy frontend examples and track IDs in
  their default covisibility graphs.
- [x] Update Eval-and-Viz snapshot fixtures, ROS snapshot construction, annotation
  frame width and recorder track-ID storage without narrowing.
- [x] Review changes, remove duplicate includes, document changed identity
  fields, and check whitespace on owned paths.
- [x] Verify no removed header includes remain in owned native code or current
  public documentation across the 16 inspected consumers. Historical development
  records remain unchanged.

## Consumer results

Repository names identify the main checkout unless explicitly labelled as a
worktree or copy. All builds used disposable sources/builds outside the owning
checkout and an installed candidate library. Results below distinguish complete
consumer suites from focused checks.

| Consumer | Propagated changes | Validation and limits |
|---|---|---|
| pyramidal-klt-for-space-nav | 10 header-include updates in the earlier organization pass | Native/demo/Python CTest passed 131/131; wrappers disabled in this pass |
| space-nav-loop-closures | 8 header-include updates in the earlier pass | 133/133 across the initial run and two Python reruns; reruns used a scratch-only conventional `build` alias required by those tests |
| nav-frontend-cpp | Includes, explicit identifier dependency and track-ID graph | Buffer/header and example compile/run pass; full configure blocked by pre-existing conflict markers in `src/CMakeLists.txt` |
| nav-frontend | Example and buffer migration | Full snapshot build passed; its sole registered test, ROS metadata, passed 1/1; buffer/header and example pass |
| cosmica-simulator-sandboxes/nav-frontend | Example and buffer migration | Buffer/header and example pass; full configure blocked by missing existing CMake files/modules |
| nav-frontend-rot-estim | Example and buffer migration | Buffer/header and example pass; full configure blocked by missing `cmake/cmake_uninstall.cmake.in` |
| msckf-revamp-worktrees/nav-frontend | Example and buffer migration | Buffer/header and example pass; full repository build not run |
| nav-frontend-implement-embeddable-klt-step | Example and buffer migration | Buffer/header and example pass; full repository build not run |
| nav-frontend-matlab-frontend-step-refactor | Example and buffer migration | Buffer/header and example pass; full repository build not run |
| nav-frontend-phase-d-profile-staging | Public include prefix, example and buffer migration | Buffer/header and example pass; full repository build not run |
| nav-frontend-phase-d-review-staging | Public include prefix, example and buffer migration | Buffer/header and example pass; full repository build not run |
| gtsam_spaceNav native-triangulation worktree | 11 camera-header updates | All six triangulation implementation files rebuilt; existing triangulation CTests passed 23/23; benchmark source compiled; full factor/dynamics suite not rerun |
| nav-backend native implementation worktree | 12 camera/identifier/location include updates | Eight public headers compile independently; full configure blocked by unavailable `gtsam_spaceNav` package |
| pyramidal-klt-compare-embeddable-step | 11 location/identifier include updates | Configure passed; native build exposed the outstanding typed-ID migration. The user confirmed that migration is already being performed concurrently |
| EvalAndVizGears_for_ComputerVision | Snapshot rename, explicit snapshot IDs, native fixtures, uint32 annotation frame and uint64 recorder identity | Native CTest passed 44/44; ROS processor and recorder built; actual bundle-to-artifact smoke preserved maximum-width track/frame values |
| slam-primitives | Owning library, renamed header/test already committed | Earlier organization suite passed 124/124; rename check passed 4 cases/20 assertions; committed headers installed for downstream checks |

Main gtsam_spaceNav and main nav-backend had no native references requiring
these header edits. Their inspected native worktrees are listed separately.

## Checks and evidence

- Installed the committed library from an exported source tree. Preserved its
  Git-derived `0.4.0` version in that disposable source tree so versioned package
  lookup does not incorrectly see the archive fallback `0.0.0`.
- Compiled and ran the buffer and track example in all nine frontend copies
  with C++20 and `-Wall -Wextra -Wconversion -Werror`. A compile-time check confirms
  each default graph indexes `CFeatureTrackID`.
- Used the native triangulation worktree's actual six implementation files and
  four existing Catch2 sources in a disposable installed-library consumer.
- Compiled all eight changed backend public headers independently using the
  owning package's include layout, the installed candidate and existing GTSAM.
  This does not substitute for the blocked backend build/runtime suite.
- Reused generated ROS interfaces only after byte-comparing every `.msg` schema
  with the committed library. Built the actual Eval-and-Viz ROS processor and
  recorder against the new native install.
- Ran the actual ROS processor with `UINT64_MAX` track ID and `UINT32_MAX` frame
  ID. Both PNG artifacts were written and parsed JSON retained the exact track
  ID. This is an in-process artifact check, not a live ROS transport benchmark.
- No MATLAB/MEX runtime, CUDA suite, broad GTSAM factor suite or live navigation
  sequence was run in this propagation pass.

At handoff, 15 of the 16 saved index manifests still match exactly. The main
pyramidal KLT index changed during concurrent work after the include-edit checks;
it was not restored or restaged here. Its 131/131 result applies to the earlier
tested snapshot, not to any subsequent concurrent implementation edits.

Disposable logs, before-state manifests, exact propagation patches and sources
are in the temporary directory named
`slam-primitives-propagation-20260930-imwr_c2d`. Earlier main-consumer checks are
in `slam-primitives-organization-20260930-jr9_iq0c`.

## Outstanding checklist

- [ ] Finish the concurrently owned KLT comparison migration and rerun its
  native/comparison tests against the committed library. The confirmed boundary
  uses uint64 native track IDs and rejects IDs above the generated frontend's
  uint32 range before conversion; preserve the generated ABI.
- [ ] Provide/integrate the native `gtsam_spaceNav` package required by the
  backend worktree, then rerun the full backend consumer build and tests.
- [ ] Resolve the existing nav-frontend-cpp CMake conflicts in their owning
  work, then rerun its full native/binding consumer checks.
- [ ] Restore the missing CMake pieces in the two incomplete legacy frontend
  copies if they must become fully buildable; the local interface probes already
  pass against the migrated library.
- [ ] Coordinate dependency pins before publishing consumers. Eval-and-Viz CPU,
  CUDA and ROS workflows, container bootstrap, README and ROS setup documentation
  still pin `05a9c72be25692c965cf688511ac45107bfd382f`; that revision lacks the new
  header/ID contract. Publish/select the new owning-library revision and update
  those bootstrap paths together. Existing pins were not changed here.
- [ ] Review and stage each consumer's coherent batch with its existing
  unrelated changes preserved. This report does not authorize a commit or push.

Header propagation is complete in the inspected scope. Full consumer acceptance
is not complete while the items above remain outstanding.
