/// @file covisibility_eviction.cpp
/// @brief Time full-window tracker updates and direct frame-slot lookups on one CPU.
/// @details Run the Release binary under taskset. CSV contains one sample per repetition.
#include "slam-primitives/covisibility/CCovisibilityGraph.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>

namespace
{
    using slam_primitives::CCovisibilityGraph;
    using slam_primitives::CFeatureTrackID;
    using slam_primitives::CFrameID;

    struct SBenchmarkGraph : CCovisibilityGraph<128, CFeatureTrackID>
    {
        using CCovisibilityGraph::CCovisibilityGraph;
        using CCovisibilityGraph::findFrameOffsetFromOldest;
    };

    constexpr unsigned warmup_steps = 384;
    constexpr unsigned timed_steps = 1024;
    constexpr unsigned repetitions = 9;
    constexpr std::array windows{50U, 100U, 128U};
    constexpr std::array feature_counts{50U, 300U, 512U};
    using Sequence = std::vector<std::vector<CFeatureTrackID>>;
    using WallClock = std::chrono::steady_clock;

    struct STimer
    {
        WallClock::time_point wall_start = WallClock::now();
        std::clock_t cpu_start = std::clock();

        void report(unsigned operations) const
        {
            const auto cpu_ticks = std::clock() - cpu_start;
            const auto elapsed = WallClock::now() - wall_start;
            const auto wall_ns = std::chrono::duration<double, std::nano>(elapsed).count();
            std::cout << ',' << (1e9 * cpu_ticks / CLOCKS_PER_SEC / operations) << ','
                      << wall_ns / operations;
        }
    };

    // Each tracker lane gets a fresh ID when its track ends. Shuffled blocks of
    // lifetimes give every batch of 128 births one track of each length 1..128.
    auto MakeSequence(unsigned feature_count) -> Sequence
    {
        std::mt19937 engine{67391};
        std::array<unsigned, 128> lifetimes;
        std::iota(lifetimes.begin(), lifetimes.end(), 1U);
        std::uint64_t next_id = 0;
        std::vector<unsigned> remaining(feature_count);
        std::vector<CFeatureTrackID> tracks(feature_count, CFeatureTrackID{0});
        Sequence sequence;
        for (unsigned step = 0; step < warmup_steps + timed_steps; ++step)
        {
            for (unsigned lane = 0; lane < feature_count; ++lane)
            {
                if (remaining[lane] == 0)
                {
                    const auto position = next_id % lifetimes.size();
                    if (position == 0)
                    {
                        std::shuffle(lifetimes.begin(), lifetimes.end(), engine);
                    }
                    remaining[lane] = lifetimes[position];
                    tracks[lane] = CFeatureTrackID{next_id++};
                }
                --remaining[lane];
            }
            sequence.push_back(tracks);
        }
        return sequence;
    }

    void PushStep(SBenchmarkGraph &graph, const Sequence &sequence, unsigned step)
    {
        const CFrameID frame{step};
        graph.pushFrame(frame);
        graph.addVisibilityLinks(frame, sequence[step]);
    }

    void MeasureSteps(unsigned window, const Sequence &sequence, unsigned rep)
    {
        SBenchmarkGraph graph{window};
        for (unsigned step = 0; step < warmup_steps; ++step)
        {
            PushStep(graph, sequence, step);
        }
        std::cout << "step," << window << ',' << sequence.front().size() << ',' << rep;
        const STimer timer;
        for (unsigned step = warmup_steps; step < warmup_steps + timed_steps; ++step)
        {
            PushStep(graph, sequence, step);
        }
        timer.report(timed_steps);

        // Consume all retained frames outside the timed interval.
        std::uint64_t checksum = 0;
        for (unsigned frame = warmup_steps + timed_steps - window; frame < sequence.size(); ++frame)
        {
            for (const auto track : graph.getVisibleFeatures(CFrameID{frame}))
            {
                checksum = checksum * 31 + track.value();
            }
        }
        std::cout << ',' << checksum << '\n';
    }

    void MeasureLookup(unsigned window, unsigned rep)
    {
        SBenchmarkGraph graph{window};
        for (unsigned frame = 0; frame < 2 * window; ++frame)
        {
            graph.pushFrame(CFrameID{frame});
        }

        // All live positions and all recently evicted IDs are equally represented
        // within their class. Shuffling breaks correlations with the loop index.
        std::vector<CFrameID> queries;
        for (unsigned cycle = 0; cycle < 1024; ++cycle)
        {
            for (unsigned frame = 0; frame < window; ++frame)
            {
                queries.emplace_back(frame);
                queries.insert(queries.end(), 3, CFrameID{window + frame});
            }
        }
        std::mt19937 engine{89321};
        std::shuffle(queries.begin(), queries.end(), engine);

        std::uint64_t checksum = 0;
        std::cout << "lookup," << window << ",0," << rep;
        const STimer timer;
        for (const auto frame : queries)
        {
            checksum += graph.findFrameOffsetFromOldest(frame).value_or(window);
        }
        timer.report(static_cast<unsigned>(queries.size()));
        std::cout << ',' << checksum << '\n';
    }
} // namespace

/// @brief Run every window and track-count combination, rotating case order across repetitions.
int main()
{
    std::cerr << "sizeof(graph<64,track>)=" << sizeof(CCovisibilityGraph<64, CFeatureTrackID>)
              << " sizeof(graph<128,track>)=" << sizeof(SBenchmarkGraph) << '\n';
    std::array<Sequence, feature_counts.size()> sequences;
    for (unsigned index = 0; index < sequences.size(); ++index)
    {
        sequences[index] = MakeSequence(feature_counts[index]);
    }
    std::cout << std::fixed << std::setprecision(3)
              << "operation,window,features,rep,cpu_ns,wall_ns,checksum\n";
    for (unsigned rep = 0; rep < repetitions; ++rep)
    {
        for (unsigned w = 0; w < windows.size(); ++w)
        {
            const auto window = windows[(rep + w) % windows.size()];
            MeasureLookup(window, rep + 1);
            for (unsigned f = 0; f < sequences.size(); ++f)
            {
                MeasureSteps(window, sequences[(rep + f) % sequences.size()], rep + 1);
            }
        }
    }
}
