# Frame eviction and lookup in the covisibility graph

## Cost at `1fa105d`

In `src/slam_primitives/covisibility/CCovisibilityGraph.h`, `pushFrame` removed the oldest frame and called `rebuildReverseIndex` (lines 98–116). The rebuild visited every surviving link (249–259). With W frames and F features per frame, that cost (W − 1) × F visits before linking the new frame. Runtime trimming also rebuilt the survivors (67–82).

`findFrameSlot` scanned from oldest to newest (237–247). Pushing a fresh ID took W comparisons, and linking the newest frame took another W. Pairwise covisibility performed two lookups before intersecting the feature lists.

## Stable slots

Each live frame keeps one physical slot. Each feature has a bit per slot and a count of observing frames. Eviction clears one bit per outgoing link and erases the feature when its count reaches zero. The count avoids searching for remaining observers. Eviction costs expected O(1 + outgoing links) with the feature hash table. Runtime trimming uses the same operation.

The ID index buckets frames by ID modulo capacity. Each bucket links its slots in arrival order, so the globally oldest frame can be unlinked in constant time even under collisions. Lookup examines only the selected bucket. Consecutive IDs occupy distinct buckets at capacity 128. IDs spaced by the capacity can all share one bucket.

Public queries still use sorted per-frame vectors. Protected reverse-index readers get ascending logical slots through `find`, `begin` and `end`. Each iterator owns its projected result. Subclasses using the former concrete map or retaining references to its values need review. [Implementation](../../src/slam_primitives/covisibility/CCovisibilityGraph.h)

## Allocation failure

With `SetID` or `CFeatureTrackID`, valid calls to `pushFrame` and `setWindowSize` allocate nothing. A duplicate frame or invalid limit leaves the graph unchanged, even if constructing `std::invalid_argument` throws `std::bad_alloc`. If `addVisibilityLinks` runs out of memory, earlier links stay, the failing feature gains no link, and later inputs are skipped. [Allocation tests](../../tests/test_covisibility/test_CCovisibilityGraphAllocations.cpp)

## Alternatives and storage

- Logical slot numbers require renumbering survivors. A sorted vector of physical observers still shifts other entries on front removal.
- A per-feature deque allows constant-time front removal and suits large, sparse windows. The mask fits inline in a feature's hash node at capacities 64 and 128. Its size grows with template capacity even for a single observation.
- A reserved frame-ID hash map still allocates a node per incoming frame. The fixed bucket table uses three 32-bit words per capacity slot and allocates no nodes. Binaries embedding a graph need a consistent rebuild.

## Reproducing the measurement

The driver measures full-window pushes and direct lookups separately. Each window and feature count gets nine repetitions on the selected CPU. The build-tree include path resolves to the current source, so compile the baseline before editing the header. [Benchmark source](../../benchmarks/covisibility_eviction.cpp)

From each Release build directory, set `repo` to the source checkout, `phase` to `before` or `after`, `cpu` to an available logical CPU, and `out` to a directory outside the checkout. The driver at `b248119` uses the lookup name in the `1fa105d` baseline header.

```sh
driver="$repo/benchmarks/covisibility_eviction.cpp"
if [ "$phase" = before ]; then
    driver="$out/before.cpp"
    git -C "$repo" show b248119:benchmarks/covisibility_eviction.cpp > "$driver"
fi
c++ -std=c++20 -O3 -DNDEBUG -Ipublic_src_include "$driver" -o "$out/$phase"
taskset -c "$cpu" "$out/$phase" > "$out/$phase.csv" 2> "$out/$phase.meta"
```
