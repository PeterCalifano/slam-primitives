# Feature tracks and covisibility

The July review and September migration plans describe several versions of the same graph. By `v0.5.0`, its reverse index produced the correct logical slots after eviction. Commit `b248119` made eviction proportional to the departing frame's links.

## How the contracts evolved

| Checkpoint | Decision and consequence |
|---|---|
| July review, `24d6b92` | Evicting a frame left stale reverse slots (B1). Linking an observation twice could add it twice to the reverse index (B2). A separate defect allowed a track to acquire a keypoint without its frame (B3). Frame lookup also scanned the ring (P8). [Original review](2026-07-15_implementation_review.md) |
| September 17–18, IDs and observations | The first two plans brought camera geometry, image observations, a flat track batch and explicit ID domains into the library. Sets use 64-bit `SetID`, tracks use a distinct 64-bit `CFeatureTrackID`, and frames use 32-bit unsigned `CFrameID`. The September 18 rework superseded the inherited track design. A track now accepts a keypoint together with a strictly increasing frame ID. Bundles return the ID type of the stored object. [Public API](../../README.md#library-usage) |
| September releases | `v0.4.0` (`1bb80de`) established the `slam-primitives/` include prefix. `v0.5.0` (`b4d1b4e`) contains the independent track and set types. Its graph rejects duplicate live frame IDs, records each link once, and rebuilds the surviving links on eviction to restore oldest-first logical slots. |
| Runtime retention, `d4160ab` | A graph can retain fewer frames than its template capacity. Shrinking immediately evicts the oldest excess frames. Growing preserves the retained history. [Window contract](../main_page.md#covisibility-frame-window) |
| Frame eviction and lookup, `b248119` | A retained frame keeps a physical slot. Eviction clears one membership bit per outgoing link. An ID lookup examines its bucket, and public queries keep their original ordering. Runtime trimming uses the same eviction path. The protected reverse-index iterator borrows its position from the graph and owns the logical slot list it returns. [Eviction and lookup design](covisibility_eviction_index.md) |
| Allocation guarantees, `352882a` | With `SetID` or `CFeatureTrackID`, valid pushes and window resizes allocate nothing. Invalid requests leave the graph intact. If allocation fails while adding links, the graph keeps the links completed before the failure. [Allocation tests](../../tests/test_covisibility/test_CCovisibilityGraphAllocations.cpp) |

## Work still open

**Bulk cleanup.** The cleanup plan's description of rebuilding the reverse index on every prune applies to the `1fa105d` baseline. The new `clearInactiveFeatures()` still filters every frame, then erases only the inactive features from the index. The update benchmark times frame insertion, eviction and linking. Timing a keep-list prune remains a separate experiment. Bundle cleanup still collects a removal list before calling `free()`. The proposed `clearTerminated()` and `removeFeatures()` APIs remain open. [Cleanup plan](active_feature_cleanup_performance_plan.md) · [Bundle implementation](../../src/slam_primitives/bundle/CFeatureSetBundle.h)

**Track covariance.** An image observation already owns a validated pixel covariance, which the flat batch carries to consumers. The September model proposal would compute covariance from each observation's lifetime history. The agreed MATLAB compatibility rule uses a one-based observation count, grows pixel standard deviation linearly, and squares it for covariance. Growth with cumulative pixel displacement is a separate proposal. Model implementation, parity testing and coefficient qualification remain open. [Image observation](../../src/slam_primitives/feature_sets/CImagePointObservation.h) · [Track batch](../../src/slam_primitives/feature_sets/CTrackObservationBatch.h)

**Consumer validation.** The September header-propagation report records 131/131 tests for its pyramidal-klt snapshot and focused buffer/header and example checks for nav-frontend-cpp. Those results predate the new graph layout. Binaries embedding the graph need a coordinated rebuild. The library passed 140/140 Release tests at `f81a975`. The standalone benchmark measures graph updates and frame lookups. The original measurements used host-native compiler tuning. The example command in the eviction note uses portable Release flags. End-to-end tracker timing remains open. [Regression tests](../../tests/test_covisibility/test_CCovisibilityGraphEviction.cpp) · [Benchmark](../../benchmarks/covisibility_eviction.cpp)

## September working records

- The September 17 plans document typed IDs and the first camera and observation types. [ID migration](2026-09-17_id_domains_and_frame_id_migration_plan.md) and [data core consolidation](2026-09-17_prototype_a_data_core_consolidation_plan.md)
- The September 18 rework superseded the inherited track design and records verification through `v0.5.0`. [Track rework and migration](2026-09-18_feature_track_rework_and_consumer_migration_plan.md)
- The September 30 propagation report records which consumer checkouts built and which checks remained open. [Header propagation report](2026-09-30_header_reorganization_consumer_propagation.md)
- The separate covariance proposal describes the models and their validation criteria. [Covariance model plan](2026-09-30_feature_track_covariance_model_plan.md)
