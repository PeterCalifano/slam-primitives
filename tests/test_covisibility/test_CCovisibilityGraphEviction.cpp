/// @file test_CCovisibilityGraphEviction.cpp
/// @brief Check frame reuse and both directions of visibility across eviction and wraparound.
#include "slam-primitives/covisibility/CCovisibilityGraph.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>

namespace
{
    using slam_primitives::CCovisibilityGraph;
    using slam_primitives::CFrameID;
    using slam_primitives::SetID;

    template <uint32_t Capacity> struct SInspectableWindow : CCovisibilityGraph<Capacity>
    {
        using CCovisibilityGraph<Capacity>::CCovisibilityGraph;
        using CCovisibilityGraph<Capacity>::findFrameOffsetFromOldest;

        /// @brief Read the oldest-first reverse slots for one feature.
        auto observers(SetID feature) const -> std::vector<uint32_t>
        {
            const auto &index = this->feature_to_frame_slots_;
            const auto it = index.find(feature);
            return it == index.end() ? std::vector<uint32_t>{} : it->second;
        }

        /// @brief Check both directions of every link against the known live frame order.
        void checkLinks(const std::vector<uint32_t> &live_frames) const
        {
            REQUIRE(this->frameCount() == live_frames.size());
            for (uint32_t slot = 0; slot < live_frames.size(); ++slot)
            {
                const CFrameID frame{live_frames[slot]};
                REQUIRE(findFrameOffsetFromOldest(frame) == slot);
                for (const auto feature : this->getVisibleFeatures(frame))
                {
                    REQUIRE(std::ranges::count(observers(feature), slot) == 1);
                }
            }
            for (const auto &[feature, slots] : this->feature_to_frame_slots_)
            {
                REQUIRE_FALSE(slots.empty());
                REQUIRE(std::ranges::is_sorted(slots));
                for (const auto slot : slots)
                {
                    REQUIRE(slot < live_frames.size());
                    const auto visible = this->getVisibleFeatures(CFrameID{live_frames[slot]});
                    REQUIRE(std::ranges::find(visible, feature) != visible.end());
                }
            }
        }
    };
} // namespace

TEST_CASE("Evicted frame IDs accept new links independently of their previous observations",
          "[covisibility][eviction]")
{
    SInspectableWindow<5> graph{3U};
    // Nonmonotone IDs sharing a remainder exercise lookup and removal in a populated bucket.
    graph.pushFrame(CFrameID{12});
    graph.addVisibilityLinks(CFrameID{12}, std::array<SetID, 4>{90, 4, 8, 4});
    graph.pushFrame(CFrameID{2});
    graph.addVisibilityLinks(CFrameID{2}, std::array<SetID, 2>{8, 2});
    graph.pushFrame(CFrameID{22});
    graph.addVisibilityLinks(CFrameID{22}, std::array<SetID, 3>{8, 90, 3});
    REQUIRE(graph.getCovisibleFeatures(CFrameID{12}, CFrameID{22}) == std::vector<SetID>{8, 90});
    REQUIRE_THROWS_AS(graph.pushFrame(CFrameID{12}), std::invalid_argument);
    graph.checkLinks({12, 2, 22});

    graph.pushFrame(CFrameID{7});
    graph.addVisibilityLinks(CFrameID{7}, std::array<SetID, 2>{6, 8});
    graph.addVisibilityLinks(CFrameID{12}, std::array<SetID, 1>{999});
    REQUIRE_FALSE(graph.findFrameOffsetFromOldest(CFrameID{12}));
    REQUIRE(graph.observers(4).empty());
    graph.pushFrame(CFrameID{12});
    graph.addVisibilityLinks(CFrameID{12}, std::array<SetID, 3>{11, 6, 6});
    graph.addVisibilityLinks(CFrameID{22}, std::array<SetID, 2>{11, 8});
    REQUIRE_FALSE(graph.findFrameOffsetFromOldest(CFrameID{2}));
    REQUIRE(std::ranges::equal(graph.getLastFrameVisibility(), std::array{6U, 11U}));
    REQUIRE(graph.getCovisibleFeatures(CFrameID{22}, CFrameID{12}) == std::vector<SetID>{11});
    REQUIRE(graph.getCovisibleFeatures(CFrameID{7}, CFrameID{12}) == std::vector<SetID>{6});
    REQUIRE(graph.observers(11) == std::vector<uint32_t>{0, 2});
    graph.checkLinks({22, 7, 12});

    graph.pushFrame(CFrameID{17});
    REQUIRE_FALSE(graph.findFrameOffsetFromOldest(CFrameID{22}));
    REQUIRE(graph.observers(90).empty());
    graph.checkLinks({7, 12, 17});
}

TEST_CASE("A shared track and late visibility links survive physical wrap and runtime trimming",
          "[covisibility][eviction][window]")
{
    SInspectableWindow<128> graph{100U};
    for (uint32_t frame = 37; frame < 228; ++frame)
    {
        graph.pushFrame(CFrameID{frame});
        graph.addVisibilityLinks(CFrameID{frame}, std::array<SetID, 2>{42, 1000U + frame});
    }
    for (const auto frame : {222U, 128U, 191U, 192U, 159U})
    {
        graph.addVisibilityLinks(CFrameID{frame}, std::array<SetID, 3>{77, 42, 77});
    }
    std::vector<uint32_t> all_slots(100);
    std::iota(all_slots.begin(), all_slots.end(), 0U);
    REQUIRE(graph.observers(42) == all_slots);
    REQUIRE(graph.observers(77) == std::vector<uint32_t>{0, 31, 63, 64, 94});

    const auto retained = graph.getVisibleFeatures(CFrameID{192});
    graph.setWindowSize(65);
    REQUIRE(graph.observers(77) == std::vector<uint32_t>{28, 29, 59});
    REQUIRE_FALSE(graph.findFrameOffsetFromOldest(CFrameID{162}));
    graph.pushFrame(CFrameID{128});
    graph.addVisibilityLinks(CFrameID{128}, std::array<SetID, 2>{800, 77});
    graph.setWindowSize(128);
    REQUIRE_FALSE(graph.findFrameOffsetFromOldest(CFrameID{163}));
    REQUIRE(graph.getVisibleFeatures(CFrameID{192}).data() == retained.data());
    REQUIRE(graph.observers(77) == std::vector<uint32_t>{27, 28, 58, 64});
    REQUIRE(graph.getCovisibleFeatures(CFrameID{192}, CFrameID{128}) == std::vector<SetID>{77});

    // Prune using a span owned by the graph, then restore a previously pruned link.
    graph.clearInactiveFeatures(graph.getVisibleFeatures(CFrameID{128}));
    graph.addVisibilityLinks(CFrameID{192}, std::array<SetID, 1>{42});
    REQUIRE(graph.observers(42) == std::vector<uint32_t>{28});
    REQUIRE(graph.observers(77) == std::vector<uint32_t>{27, 28, 58, 64});
    std::vector<uint32_t> live_frames(64);
    std::iota(live_frames.begin(), live_frames.end(), 164U);
    live_frames.push_back(128);
    graph.checkLinks(live_frames);
}

TEST_CASE("Copied and moved windows retain independent frame and feature lookups",
          "[covisibility][eviction]")
{
    SInspectableWindow<4> original{3U};
    for (const auto frame : {8U, 0U, 9U, 4U})
    {
        original.pushFrame(CFrameID{frame});
        original.addVisibilityLinks(CFrameID{frame}, std::array<SetID, 2>{99, frame});
    }
    auto copy = original;
    auto moved = std::move(copy);
    moved.pushFrame(CFrameID{8});
    moved.addVisibilityLinks(CFrameID{8}, std::array<SetID, 1>{17});
    original.setWindowSize(1);
    REQUIRE(original.observers(99) == std::vector<uint32_t>{0});
    REQUIRE(moved.observers(99) == std::vector<uint32_t>{0, 1});
    REQUIRE(moved.observers(17) == std::vector<uint32_t>{2});
    moved.checkLinks({9, 4, 8});
    original.checkLinks({4});
}
