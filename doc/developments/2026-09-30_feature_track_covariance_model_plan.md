# Feature-track covariance models: design and implementation plan

Date: 2026-09-30
Status: design for the next development batch; covariance implementation has not started.

## Goal and batch boundary

Provide reusable, header-only C++20 pixel covariance models driven by lifetime
observation count and cumulative image displacement. Preserve the existing
MATLAB sigma-growth behavior through an explicit compatibility model. Evaluate
uncertainty for each observation before selecting observations for handoff.

The committed set/track and typed-ID batch, including the approved snapshot
header rename (`b4d1b4e`), is a separate batch. This plan remains unstaged. It does not
implement covariance support, change MATLAB behavior, refit coefficients, or
activate new noise models in a downstream estimator.

## Inspected MATLAB prototypes and current C++ contracts

Paths below are relative to the named repository. Findings are from source
inspection on this date, not from running MATLAB tests.

| Repository | Source | Observed contract |
|---|---|---|
| nav-backend | `matlab/src/datastructs/SFeatTrackLinearCovarianceModel.m:48` | `evalAtFrame(n)` returns pixel standard deviation, linear in its input; `getNoiseModelAtFrame` constructs a two-dimensional isotropic GTSAM Sigma model |
| nav-backend | `matlab/src/datastructs/SSpaceNavBackendConfig.m:135` | Current configuration defaults: base sigma 0.5 px, reference sigma 2.5 px, reference count 30 |
| nav-backend | `matlab/utils/simulation_builders/BackEndFactory.m:172` | Model coefficients come from configuration; disabling the model selects the fixed-noise path |
| nav-frontend | `matlab/datastructs/SFeatureTrack.m:22` | Each observation has a one-based lifetime count; the last count persists across retention/cropping |
| nav-frontend | `matlab/datastructs/SFeatureTrack.m:219` | `RetainFrameSamples` preserves observation counts while compacting samples |
| nav-backend | `matlab/src/BuildProjFactorsFromFeatureSet.m:52` | Selected factors use the corresponding lifetime observation counts, not selected-view order |
| nav-backend | `matlab/src/CBackEndInitializer.m:2949` | Triangulation obtains per-view sigma from lifetime counts |
| nav-backend | `matlab/tests/testBackEndInitializer.m:477` | A regression distinguishes squared sigma from sigma, lifetime count from local selected-view count, and extrapolation from clamping |
| nav-backend | `matlab/src/RunSmootherUpdate.m:470`, `matlab/src/CGraphEstimator.m:1945` | These inspected paths still use full retained-track column indices for age; audit them before claiming cropping parity across all MATLAB consumers |
| slam-primitives | `src/slam_primitives/feature_sets/CFeatureTrack.h` | Append-only bounded paired pixels/frames; no covariance or cropping API |
| slam-primitives | `src/slam_primitives/feature_sets/CImagePointObservation.h` | Owns an immutable validated 2x2 pixel covariance |
| slam-primitives | `src/slam_primitives/feature_sets/CFeatureTrackBatch.h` (September name) | Owns observations and transports their individual covariances. The header was renamed in `f81a975`. [CTrackObservationBatch.h](../../src/slam_primitives/feature_sets/CTrackObservationBatch.h) |
| slam-primitives | `src/slam_primitives/feature_sets/feature_track_snapshot.h` | Copies locations, frames, ID and termination state; currently has no uncertainty payload |

The MATLAB model class has its own constructor defaults, 0.25 px, 1.0 px and
50 observations. These differ from the current backend configuration defaults.
Do not silently choose either set as new library defaults. Older investigation
notes contain other historical values; the current source is authoritative.

## 1. Mathematical contracts

### Compatibility: linear sigma growth

For lifetime observation ordinal `n >= 1`, reproduce:

```text
sigma(n) = sigma_base + (sigma_reference - sigma_base) * n / reference_count
Sigma(n) = sigma(n)^2 * I_2
```

This is linear in standard deviation, not in covariance. The first observation
uses `n = 1`, so its sigma already exceeds `sigma_base` when the slope is positive.
The reference value is reached at `reference_count`; it is not a maximum and
must not clamp later observations. Frame IDs are not the model input.

The user confirmed this existing MATLAB model on 2026-09-30. Its sigma-to-variance
conversion is a compatibility requirement; the displacement extension below
remains proposed for review.

Proposed name: `CLinearTrackSigmaModel`. Parameters are required explicitly and
named `baseSigmaPx`, `referenceSigmaPx`, and `referenceObservationCount`.
Expose both `sigmaPx(progress)` and `pixelCovariance(progress)` so conversion to
variance is explicit and implemented once.

For the MATLAB class defaults, the following are analytical comparison fixtures:

| Lifetime ordinal | sigma [px] | diagonal covariance [px squared] |
|---|---:|---:|
| 1 | 0.265 | 0.070225 |
| 50 | 1.0 | 1.0 |
| 60 | 1.15 | 1.3225 |

### New model: linear covariance growth

For the observation at lifetime ordinal `n`, with cumulative displacement `D_n`:

```text
D_1 = 0
D_n = sum from j=2 to n of hypot(u_j - u_(j-1), v_j - v_(j-1))
Sigma(n, D_n) = Sigma_base + (n - 1) * Q_count + D_n * Q_displacement
```

- `Sigma_base`: 2x2 pixel covariance, units px squared.
- `Q_count`: 2x2 covariance growth per accepted tracking transition, units px
  squared per transition.
- `Q_displacement`: 2x2 covariance growth per pixel traveled, units px squared
  per px of cumulative displacement.
- All three matrices are finite, symmetric and positive semidefinite.
- Nonnegative scalar multipliers preserve positive semidefiniteness. Consumers
  requiring invertible covariance must choose a positive-definite baseline.

Proposed name: `CLinearTrackCovarianceModel`. It returns a full 2x2 covariance;
scalar isotropic coefficients can be supplied as diagonal matrices. Setting
one growth matrix to zero provides count-only or displacement-only behavior;
setting both to zero provides a constant model without a mode switch.

Cumulative displacement means traveled image distance, not the distance between
first and last pixels. A track moving `(0,0) -> (3,4) -> (0,0)` has `D = 10 px`.
Returning to its starting pixel must not erase accumulated model growth.

Use each observation's prefix statistics. Adding future observations must not
change already exported covariance. Sparse selection must not restart the count
or recompute displacement from only the selected pixels.

### Validation and failures

Reject nonfinite or negative displacement, zero lifetime ordinal, invalid model
parameters, and nonfinite pixel inputs used to derive displacement. Sigma-model
parameters require finite positive sigmas, an ordered reference sigma, and a
positive reference count. Report invalid public inputs through standard
exceptions. Detect numeric overflow in accumulation, sigma evaluation, squaring,
and covariance evaluation before returning a result. Never clamp silently.

Reuse `detail/covariance_validation.h` for matrix validation. A singular PSD
covariance is valid at the primitive boundary; adapters whose estimator
requires positive definiteness must validate that stronger contract explicitly.

## 2. Ownership, API and organization

Keep the model separate from track storage. Model coefficients are immutable
value state; tracks own observations; consumers choose and configure models.
No runtime inheritance, GTSAM dependency, hidden global defaults, or forced
covariance allocation belongs in the core model.

Proposed organization:

| Header | Contents |
|---|---|
| `feature_sets/track_covariance_models.h` | `SFeatureTrackProgress`, `TrackCovarianceModel`, the two concrete model classes, and progress extraction helpers |
| `feature_sets/feature_track_observations.h` | Conversion from a complete track plus a model into owning `CImagePointObservation` values |
| `tests/test_feature_sets/test_track_covariance_models.cpp` | Model contracts, prefix statistics, parity and numerical boundaries |
| `tests/test_feature_sets/test_feature_track_observations.cpp` | Covariance materialization and selection/handoff behavior |

`SFeatureTrackProgress` contains `observation_count` (one-based uint32) and
`cumulative_displacement_px` (double). The concept requires a const
`pixelCovariance(progress)` query returning `Eigen::Matrix2d`. It checks the API;
validation and tests establish its numerical contract.

The progress record is transparent input data. Models and extraction helpers
validate it at their public boundaries; the aggregate itself does not enforce
an invariant through construction or assignment.

Initially derive progress from complete append-only tracks: one sequential pass
produces all prefix statistics, in O(N), without rescanning every prefix. A
consumer retaining only a cropped window must preserve each observation's
lifetime progress or materialize covariance before cropping. Missing history
must be explicit; there is no fallback to retained-window length.

The observation-conversion adapter checks the track has an ID where batch
construction needs one, evaluates each prefix, and constructs immutable
`CImagePointObservation` values. A caller-supplied output range is preferable
where bounded storage is required; an owning vector adapter is acceptable for
the existing flat batch. Specify ownership and allocations in the API docs.

Avoid adding mandatory covariance state or a new template argument to every
`CFeatureTrack`. If later profiling justifies cached progress, introduce a
separate opt-in policy and preserve paired append/assignment invariants.

Existing plain snapshots remain a location/frame transport. Export covariance
through image-observation/batch adapters. Extend snapshot or ROS schemas only
when an identified consumer requires that additional payload.

## 3. Consumer integration and empirical limits

- Native frontend/KLT owns the choice of model, coefficients and evaluation at
  the accepted-observation boundary. A rejected candidate does not advance
  progress. Explicitly distinguish tracking steps from elapsed physical frames.
- Native backend/GTSAM consumes the supplied per-observation covariance and
  performs estimator-specific positive-definiteness checks. Preserve projection
  residuals and factor mathematics.
- Triangulation and projection factors must use the same observation covariance.
  Do not independently reconstruct noise from a selected-view index.
- Age/displacement growth is a configurable empirical model. Model support and
  parity tests do not establish calibrated coverage or tracking reliability.
- Residual/Hessian diagnostics, non-convergence handling, adaptive anisotropy,
  and wrong-correspondence rejection are separate future developments. Preserve
  the possibility of those models through the same static callable contract.
- Do not add pose/attitude covariance to pixel covariance when the estimator
  already models that uncertainty in its state or camera view.
- Do not transplant older fitted coefficients. Fit/promote new coefficients
  only using declared sequence/family holdouts and independent errors; keep an
  explicitly selected compatibility model available during qualification.

## 4. Staged TODO

### Stage 0 — Source audit and reviewable decisions

- [x] Inspect MATLAB model, frontend lifetime-count storage, backend consumers,
  configuration and extrapolation/cropping regression source.
- [x] Record sigma-versus-covariance growth and one-based MATLAB indexing.
- [x] Confirm the existing MATLAB model with the user and retain its sigma-to-variance contract.
- [x] Record constructor/configuration default differences and remaining
  column-index-based MATLAB call paths.
- [x] Define displacement as cumulative image path length and evaluate prefixes.
- [ ] Review the proposed model names, matrix coefficients and adapter ownership
  before implementation; distinguish accepted design from unqualified values.

### Stage 1 — Core models and contracts

- [ ] Implement immutable compatibility sigma and true linear covariance models.
- [ ] Implement progress input data, boundary validation and the static model concept.
- [ ] Add direct analytical cases, MATLAB comparison fixtures, extrapolation,
  invalid coefficients, PSD/singular matrices and arithmetic-overflow coverage.
- [ ] Compile each new public header independently and verify installed exports.

### Stage 2 — Per-observation materialization

- [ ] Derive lifetime prefix counts and cumulative displacement in one pass.
- [ ] Build owning observations with covariance using the existing validation.
- [ ] Specify empty-track, unknown-ID, nonfinite-pixel, lifetime-counter and
  allocation behavior; preserve source state on failure.
- [ ] Test stationary, moving, returning, sparse-frame and sparse-selection
  tracks; verify earlier observations are unchanged when a track is extended.
- [ ] Verify copies, retained subsets and flat batches preserve model output;
  require explicit lifetime metadata if original history is unavailable.
- [ ] Add a runnable example showing constant, count-only and displacement-only
  choices, sigma units, and the resulting covariance matrices.

### Stage 3 — Concurrent consumer adoption

- [ ] Inventory current main repositories and authorized worktrees; preserve
  each existing index and exclude nested vendor/submodule sources.
- [ ] Record functional native/binding/ROS baselines before changing consumers.
- [ ] Add explicit model configuration and per-observation evaluation in native
  frontend/KLT; preserve generated tracker ABIs and accepted-observation order.
- [ ] Route resulting covariances through native backend triangulation and graph
  projection noise; check same-observation weighting at both boundaries.
- [ ] Audit MATLAB column-index-based call sites and document any intentional
  compatibility differences; change them only in a separately reviewed batch.
- [ ] Add binding or ROS uncertainty fields only for a concrete consumer, with
  unit conventions and explicit presence; do not widen schemas speculatively.
- [ ] Rebuild/test each previously functional consumer against the candidate
  install. Record blocked or unrun checks and avoid unrelated repair work.

### Stage 4 — Qualification and final handoff

- [ ] Verify model behavior, exports, independent headers and a disposable
  installed consumer; reuse unchanged earlier evidence where applicable.
- [ ] Run source-to-C++ MATLAB parity when MATLAB is available; label analytical
  fixtures separately if MATLAB execution remains unrun.
- [ ] Review numerical contracts, ownership, comments, formatting and the full
  candidate diff; keep this batch separate from the committed typed-ID changes.
- [ ] Record validation commands, consumer results and remaining limitations.
- [ ] Request staging/commit only after a concrete reviewed result; no automatic
  promotion of covariance coefficients or estimator defaults.

## Current evidence and outstanding work

This file records a source-backed design only. No covariance implementation,
MATLAB execution, coefficient fitting, new ROS schema, or downstream covariance
activation was performed. The current covariance validation fixes belong to the
committed batch; this plan adds support for model evaluation in a future one.
