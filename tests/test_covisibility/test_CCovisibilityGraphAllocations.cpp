/// @file test_CCovisibilityGraphAllocations.cpp
/// @brief Exercise frame updates and visibility-link failures under allocation pressure.
#include "slam-primitives/covisibility/CCovisibilityGraph.h"
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>
#ifdef _MSC_VER
#include <malloc.h>
#endif

namespace
{
    struct SAllocationProbe
    {
        std::optional<std::size_t> fail_at;
        std::size_t calls{};
    };

    thread_local SAllocationProbe *active_probe{};

    // Keep Catch2 reporting, fixture setup and query allocations outside the measured call.
    template <typename Operation>
    void withAllocationProbe(SAllocationProbe &probe, Operation operation)
    {
        struct SRestore
        {
            SAllocationProbe *previous;
            ~SRestore()
            {
                active_probe = previous;
            }
        } restore{std::exchange(active_probe, &probe)};
        operation();
    }

    void countAllocation()
    {
        if (active_probe && ++active_probe->calls == active_probe->fail_at)
        {
            throw std::bad_alloc{};
        }
    }

} // namespace

// Each test source is a separate executable. Count standard-allocator requests of either alignment.
void *operator new(std::size_t size)
{
    countAllocation();
    if (void *ptr = std::malloc(std::max(size, std::size_t{1})))
    {
        return ptr;
    }
    throw std::bad_alloc{};
}

void *operator new(std::size_t size, std::align_val_t alignment)
{
    countAllocation();
    size = std::max(size, std::size_t{1});
    const auto align = static_cast<std::size_t>(alignment);
#ifdef _MSC_VER
    if (void *ptr = _aligned_malloc(size, align))
#else
    void *ptr{};
    if (posix_memalign(&ptr, align, size) == 0)
#endif
    {
        return ptr;
    }
    throw std::bad_alloc{};
}

// Keeping the allocation boundary out of line avoids GCC diagnosing an inlined free as a
// mismatched delete at the caller of the replacement operator new.
#ifdef __GNUC__
[[gnu::noinline]]
#endif
void operator delete(void *ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void *ptr, std::align_val_t) noexcept
{
#ifdef _MSC_VER
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}
void operator delete(void *ptr, std::size_t) noexcept
{
    ::operator delete(ptr);
}
void operator delete(void *ptr, std::size_t, std::align_val_t a) noexcept
{
    ::operator delete(ptr, a);
}

namespace
{
    using slam_primitives::CCovisibilityGraph;
    using slam_primitives::CFeatureTrackID;
    using slam_primitives::CFrameID;
    using slam_primitives::SetID;

    template <typename ID> struct SInspectableFrameWindow : CCovisibilityGraph<4U, ID>
    {
        using CCovisibilityGraph<4U, ID>::CCovisibilityGraph;
        using CCovisibilityGraph<4U, ID>::findFrameOffsetFromOldest;

        auto observers() const -> std::map<ID, std::vector<std::uint32_t>>
        {
            std::map<ID, std::vector<std::uint32_t>> result;
            for (const auto &[id, slots] : this->feature_to_frame_slots_)
            {
                result.emplace(id, slots);
            }
            return result;
        }
    };

    template <typename ID> auto featureIDs(std::initializer_list<SetID> values) -> std::vector<ID>
    {
        return std::vector<ID>(values.begin(), values.end());
    }

    template <typename ID>
    void pushFrameWithFeatures(SInspectableFrameWindow<ID> &graph, CFrameID frame,
                               std::initializer_list<SetID> features)
    {
        graph.pushFrame(frame);
        graph.addVisibilityLinks(frame, featureIDs<ID>(features));
    }

    constexpr CFrameID first{9U}, second{1U}, third{5U}, incoming{13U}, missing{17U};

    template <typename ID> auto makeFullWindowWithSharedFeatures() -> SInspectableFrameWindow<ID>
    {
        SInspectableFrameWindow<ID> graph{3U};
        pushFrameWithFeatures(graph, first, {90, 11, 20});
        pushFrameWithFeatures(graph, second, {20, 7});
        pushFrameWithFeatures(graph, third, {50, 20});
        return graph;
    }

    template <typename ID>
    void requireMatchingGraphQueries(const SInspectableFrameWindow<ID> &actual,
                                     const SInspectableFrameWindow<ID> &expected)
    {
        constexpr std::array frames{first, second, third, incoming, missing};
        REQUIRE(actual.getWindowSize() == expected.getWindowSize());
        REQUIRE(actual.frameCount() == expected.frameCount());
        REQUIRE(
            std::ranges::equal(actual.getLastFrameVisibility(), expected.getLastFrameVisibility()));
        REQUIRE(actual.observers() == expected.observers());
        for (auto frame : frames)
        {
            REQUIRE(actual.findFrameOffsetFromOldest(frame) ==
                    expected.findFrameOffsetFromOldest(frame));
            REQUIRE(std::ranges::equal(actual.getVisibleFeatures(frame),
                                       expected.getVisibleFeatures(frame)));
            for (auto other : frames)
            {
                REQUIRE(actual.getCovisibleFeatures(frame, other) ==
                        expected.getCovisibleFeatures(frame, other));
            }
        }
    }
} // namespace

TEMPLATE_TEST_CASE("Eviction and multi-frame trimming use no allocations",
                   "[covisibility][allocation]", SetID, CFeatureTrackID)
{
    auto graph = makeFullWindowWithSharedFeatures<TestType>();
    SAllocationProbe push{1U};
    withAllocationProbe(push, [&] { graph.pushFrame(incoming); });
    REQUIRE(push.calls == 0U);
    SInspectableFrameWindow<TestType> expected{3U};
    pushFrameWithFeatures(expected, second, {7, 20});
    pushFrameWithFeatures(expected, third, {20, 50});
    expected.pushFrame(incoming);
    requireMatchingGraphQueries(graph, expected);

    graph.addVisibilityLinks(incoming, featureIDs<TestType>({7, 64}));
    SAllocationProbe trim{1U};
    withAllocationProbe(trim, [&] { graph.setWindowSize(1U); });
    REQUIRE(trim.calls == 0U);
    SInspectableFrameWindow<TestType> remaining{1U};
    pushFrameWithFeatures(remaining, incoming, {7, 64});
    requireMatchingGraphQueries(graph, remaining);
}

TEMPLATE_TEST_CASE(
    "Invalid frame operations preserve all queries even if a diagnostic allocation fails",
    "[covisibility][allocation]", SetID, CFeatureTrackID)
{
    auto graph = makeFullWindowWithSharedFeatures<TestType>();
    const auto expected = makeFullWindowWithSharedFeatures<TestType>();
    const auto *const original_data = graph.getVisibleFeatures(first).data();
    const auto check_rejection = [&](auto operation)
    {
        for (const auto fail_at : std::array<std::optional<std::size_t>, 2>{std::nullopt, 1U})
        {
            CAPTURE(fail_at);
            SAllocationProbe probe{fail_at};
            bool rejected = false;
            try
            {
                withAllocationProbe(probe, operation);
            }
            catch (const std::invalid_argument &)
            {
                rejected = true;
            }
            catch (const std::bad_alloc &)
            {
                rejected = fail_at.has_value();
            }
            REQUIRE(rejected);
            REQUIRE(graph.getVisibleFeatures(first).data() == original_data);
            requireMatchingGraphQueries(graph, expected);
        }
    };
    check_rejection([&] { graph.pushFrame(first); });
    check_rejection([&] { graph.setWindowSize(0U); });
    check_rejection([&] { graph.setWindowSize(5U); });
}

TEMPLATE_TEST_CASE("Each failed visibility allocation retains precisely the completed input prefix",
                   "[covisibility][allocation]", SetID, CFeatureTrackID)
{
    const auto batch =
        featureIDs<TestType>({20, 7, 42, 7, 6, 37, 8, 90, 30, 1, 2, 3, 4, 5, 9, 10, 12, 14});
    auto measured = makeFullWindowWithSharedFeatures<TestType>();
    auto prefix = makeFullWindowWithSharedFeatures<TestType>();
    std::size_t fail_at = 0;
    for (std::size_t input_index = 0; input_index < batch.size(); ++input_index)
    {
        const auto single = std::span<const TestType>{batch}.subspan(input_index, 1U);
        // Locate this feature's allocation sites by exercising the public single-link call.
        // The twin below has received only complete, preceding inputs.
        SAllocationProbe allocations{std::nullopt};
        withAllocationProbe(allocations, [&] { measured.addVisibilityLinks(third, single); });
        for (std::size_t site = 0; site < allocations.calls; ++site)
        {
            auto graph = makeFullWindowWithSharedFeatures<TestType>();
            SAllocationProbe failure{++fail_at};
            CAPTURE(fail_at, input_index);
            REQUIRE_THROWS_AS(
                withAllocationProbe(failure, [&] { graph.addVisibilityLinks(third, batch); }),
                std::bad_alloc);
            REQUIRE(failure.calls == fail_at);
            requireMatchingGraphQueries(graph, prefix);
        }
        prefix.addVisibilityLinks(third, single);
    }

    auto graph = makeFullWindowWithSharedFeatures<TestType>();
    SAllocationProbe success{fail_at + 1U};
    withAllocationProbe(success, [&] { graph.addVisibilityLinks(third, batch); });
    REQUIRE(success.calls == fail_at);
    requireMatchingGraphQueries(graph, prefix);
    REQUIRE(graph.getCovisibleFeatures(first, third) == featureIDs<TestType>({20, 90}));
}
