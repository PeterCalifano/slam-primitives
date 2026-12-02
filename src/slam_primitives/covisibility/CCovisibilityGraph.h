/// @file CCovisibilityGraph.h
/// @brief Defines a frame window of visible typed feature identifiers.
/// @details Frame and feature indexes use stable slots until their frame leaves the window.

#pragma once
#include "slam-primitives/containers/CCircularBuffer.h"
#include "slam-primitives/types/identifiers.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace slam_primitives
{

    /// @brief Sliding-window covisibility graph for feature visibility tracking.
    ///
    /// Maintains a circular buffer of at most getWindowSize() frames, each storing
    /// the sorted set of feature IDs visible in that frame. Provides queries for
    /// per-frame visibility, pairwise covisibility (set intersection), and a
    /// reverse index from feature ID to frame slots.
    ///
    /// The runtime window defaults to the fixed MAX_FRAMES storage capacity.
    /// When the window is full, pushFrame() evicts the oldest frame and its
    /// index entries. clearInactiveFeatures() removes stale feature IDs that are
    /// no longer active in the bundle.
    ///
    /// @tparam MAX_FRAMES Fixed storage capacity and maximum runtime window size.
    /// @tparam FeatureIDT  Identifier domain of visible features.
    template <uint32_t MAX_FRAMES = 64, BundleIdentifier FeatureIDT = SetID>
    class CCovisibilityGraph
    {
      public:
        using IDType = FeatureIDT; ///< Identifier domain indexed by the graph.

        /// @brief Per-frame record of visible feature IDs (kept sorted for fast intersection).
        struct SFrameEntry
        {
            /// @brief Frame identifier associated with this entry.
            CFrameID frame_id{};

            /// @brief Sorted list of feature IDs visible in @ref frame_id.
            std::vector<IDType> visible_features;
        };

        static_assert(std::is_nothrow_default_constructible_v<SFrameEntry> &&
                          std::is_nothrow_move_assignable_v<SFrameEntry>,
                      "Releasing and replacing a frame ring slot must not throw");

        /// @brief Construct an empty graph retaining up to MAX_FRAMES frames.
        CCovisibilityGraph() = default;

        /// @brief Construct an empty graph with a runtime retention limit.
        /// @param window_size Number of frames to retain, from 1 through MAX_FRAMES.
        /// @throws std::invalid_argument For a limit outside the fixed capacity.
        explicit CCovisibilityGraph(uint32_t window_size)
        {
            setWindowSize(window_size);
        }

        /// @brief Change retention, immediately removing oldest excess frames.
        /// Increasing the limit preserves retained frames without restoring evicted
        /// history. Trimming invalidates spans into removed frames.
        /// With SetID or CFeatureTrackID, a valid call allocates nothing.
        /// @param window_size Number of frames to retain, from 1 through MAX_FRAMES.
        /// @throws std::invalid_argument Without mutation for an invalid limit.
        /// @throws std::bad_alloc Without mutation if allocating the validation message fails.
        void setWindowSize(uint32_t window_size)
        {
            if (window_size == 0U || window_size > MAX_FRAMES)
            {
                throw std::invalid_argument(
                    "CCovisibilityGraph: window size must be within fixed capacity");
            }
            while (frames_.size() > window_size)
            {
                evictOldestFrame();
            }
            window_size_ = window_size;
        }

        /// @brief Return the configured frame-retention limit, independent of frameCount().
        [[nodiscard]] auto getWindowSize() const noexcept -> uint32_t
        {
            return window_size_;
        }

        /// @brief Register a new frame in the sliding window.
        ///
        /// If the internal window is full, the oldest frame entry is evicted and
        /// its reverse-index mappings are removed. Spans into that frame become invalid.
        /// With SetID or CFeatureTrackID, a valid call allocates nothing.
        /// @param id Frame identifier to append.
        /// @throws std::invalid_argument Without mutation if @p id is already live,
        /// including when that frame would otherwise be evicted by this insertion.
        /// @throws std::bad_alloc Without mutation if allocating the validation message fails.
        void pushFrame(CFrameID id)
        {
            if (findFrameOffsetFromOldest(id))
            {
                throw std::invalid_argument("CCovisibilityGraph: duplicate live frame ID");
            }
            if (frames_.size() == window_size_)
            {
                evictOldestFrame();
            }
            const auto slot = physicalSlot(frames_.size());
            frames_.push_back(SFrameEntry{id, {}});
            appendToFrameBucket(id, slot);
        }

        /// @brief Add frame-to-feature visibility links for an existing frame.
        ///
        /// Input feature IDs are inserted in sorted order and duplicates are ignored
        /// in the per-frame list. If @p frame is not present in the current window,
        /// the method performs no operation.
        /// @param frame Frame identifier that receives visibility links.
        /// @param features Feature IDs to mark as visible in @p frame.
        /// @throws std::bad_alloc If link allocation fails. With SetID or CFeatureTrackID,
        /// earlier links remain, the failing feature gains no link to this frame or new
        /// reverse-index entry, and later inputs are skipped.
        void addVisibilityLinks(CFrameID frame, std::span<const IDType> features)
        {
            auto slot = findFrameOffsetFromOldest(frame);
            if (!slot.has_value())
            {
                return;
            }

            auto &entry = frames_[*slot];
            const auto physical = physicalSlot(*slot);
            for (auto fid : features)
            {
                auto pos = std::lower_bound(entry.visible_features.begin(),
                                            entry.visible_features.end(), fid);
                if (pos == entry.visible_features.end() || *pos != fid)
                {
                    auto [it, inserted] = feature_to_frame_slots_.memberships_.try_emplace(fid);
                    try
                    {
                        entry.visible_features.insert(pos, fid);
                    }
                    catch (...)
                    {
                        if (inserted)
                        {
                            feature_to_frame_slots_.memberships_.erase(it);
                        }
                        throw;
                    }
                    it->second.slots.set(physical);
                    ++it->second.count;
                }
            }
        }

        /// @brief Get features visible in a specific frame.
        /// @param frame Frame identifier to query.
        /// @return Span over the frame's visible feature IDs, or an empty span if
        ///         the frame is not in the current window.
        auto getVisibleFeatures(CFrameID frame) const -> std::span<const IDType>
        {
            auto slot = findFrameOffsetFromOldest(frame);
            if (!slot.has_value())
            {
                return {};
            }
            return std::span<const IDType>(frames_[*slot].visible_features);
        }

        /// @brief Get visibility list for the most recently pushed frame.
        /// @return Span over the newest frame's visible features, or an empty span
        ///         if the graph contains no frames.
        auto getLastFrameVisibility() const -> std::span<const IDType>
        {
            if (frames_.empty())
            {
                return {};
            }
            return std::span<const IDType>(frames_.back().visible_features);
        }

        /// @brief Compute pairwise covisibility between two frames.
        ///
        /// The result is the sorted intersection of the two per-frame visibility
        /// lists. If either frame is missing from the window, an empty vector is
        /// returned.
        /// @param a First frame identifier.
        /// @param b Second frame identifier.
        /// @return Sorted vector of feature IDs visible in both frames.
        auto getCovisibleFeatures(CFrameID a, CFrameID b) const -> std::vector<IDType>
        {
            auto slot_a = findFrameOffsetFromOldest(a);
            auto slot_b = findFrameOffsetFromOldest(b);
            if (!slot_a.has_value() || !slot_b.has_value())
            {
                return {};
            }

            const auto &va = frames_[*slot_a].visible_features;
            const auto &vb = frames_[*slot_b].visible_features;

            std::vector<IDType> result;
            std::set_intersection(va.begin(), va.end(), vb.begin(), vb.end(),
                                  std::back_inserter(result));
            return result;
        }

        /// @brief Remove visibility entries for features no longer active.
        ///
        /// Prunes stale feature IDs from all frame visibility lists and the reverse index.
        /// @param active_feature_ids Feature IDs that should be retained.
        void clearInactiveFeatures(std::span<const IDType> active_feature_ids)
        {
            // Build active set for fast lookup
            std::unordered_map<IDType, bool> active_set;
            for (auto id : active_feature_ids)
            {
                active_set[id] = true;
            }

            for (uint32_t i = 0; i < frames_.size(); ++i)
            {
                auto &features = frames_[i].visible_features;
                std::erase_if(features, [&](IDType fid) { return active_set.count(fid) == 0; });
            }
            std::erase_if(feature_to_frame_slots_.memberships_,
                          [&](const auto &entry) { return !active_set.contains(entry.first); });
        }

        /// @brief Get the number of frames currently retained in the window.
        /// @return Number of frame entries in the graph.
        auto frameCount() const -> uint32_t
        {
            return frames_.size();
        }

      protected:
        // PROTECTED MEMBER FUNCTIONS

        /// @brief Locate a frame through its ID bucket and return its logical ring position.
        /// @param frame Frame identifier to locate.
        /// @return Zero-based offset from the oldest retained frame, or std::nullopt if absent.
        auto findFrameOffsetFromOldest(CFrameID frame) const -> std::optional<uint32_t>
        {
            const auto tail = bucket_tails_[frame.value() % MAX_FRAMES];
            if (tail != 0U)
            {
                auto physical = tail - 1U;
                do
                {
                    const auto &entry = bucket_entries_[physical];
                    if (entry.id == frame)
                    {
                        return logicalSlot(physical);
                    }
                    physical = entry.next;
                } while (physical != tail - 1U);
            }
            return std::nullopt;
        }

        /// @brief Rebuild the frame-ID lookup and feature observer lists after editing frames_.
        void rebuildFrameAndFeatureIndexes()
        {
            decltype(feature_to_frame_slots_.memberships_) rebuilt;
            for (uint32_t slot = 0; slot < frames_.size(); ++slot)
            {
                for (auto fid : frames_[slot].visible_features)
                {
                    auto &membership = rebuilt[fid];
                    membership.slots.set(physicalSlot(slot));
                    ++membership.count;
                }
            }
            feature_to_frame_slots_.memberships_.swap(rebuilt);
            bucket_tails_.fill(0U);
            for (uint32_t slot = 0; slot < frames_.size(); ++slot)
            {
                appendToFrameBucket(frames_[slot].frame_id, physicalSlot(slot));
            }
        }

      private:
        /// @brief Convert a physical slot to its oldest-first position in the window.
        /// @details A physical slot stays with its frame across evictions and window resizes.
        /// @param physical Physical slot of a retained frame.
        /// @return Logical slot, 0 for the oldest frame.
        [[nodiscard]] auto logicalSlot(uint32_t physical) const -> uint32_t
        {
            const auto front = feature_to_frame_slots_.oldest_slot_;
            return physical >= front ? physical - front : MAX_FRAMES - (front - physical);
        }

        /// @brief Convert an oldest-first position in the window to its physical slot.
        /// @param logical Logical slot, 0 for the oldest frame.
        /// @return Physical slot in the fixed frame arrays.
        [[nodiscard]] auto physicalSlot(uint32_t logical) const -> uint32_t
        {
            return (uint64_t{feature_to_frame_slots_.oldest_slot_} + logical) % MAX_FRAMES;
        }

        /// @brief Frames that observe one feature, as one bit per physical slot.
        struct SObservingFrameSlots
        {
            /// @brief Bit set for each physical slot whose frame observes the feature.
            std::bitset<MAX_FRAMES> slots;

            /// @brief Number of set bits, so eviction detects the last observer without a scan.
            uint32_t count{};

            /// @brief Return the observing frames as ascending logical slots.
            /// @param front Physical slot of the oldest retained frame.
            /// @return Oldest-first logical slots of the observing frames.
            auto logicalSlots(uint32_t front) const -> std::vector<uint32_t>
            {
                std::vector<uint32_t> result;
                result.reserve(count);
                auto physical = front;
                for (uint32_t logical = 0; result.size() < count; ++logical)
                {
                    if (slots[physical])
                    {
                        result.push_back(logical);
                    }
                    physical = (physical + 1U) % MAX_FRAMES;
                }
                return result;
            }
        };

        /// @brief Reverse index from each feature to the frames that observe it.
        /// @details Protected readers see oldest-first logical slot lists, as before the
        /// physical slots. The iterator translates only the requested feature on dereference
        /// and stores no pointer into the graph.
        class CFeatureFrameIndex
        {
            friend CCovisibilityGraph;
            using Members = std::unordered_map<IDType, SObservingFrameSlots>;

            /// @brief Observing frames of each indexed feature.
            Members memberships_;

            /// @brief Physical slot of the oldest retained frame.
            uint32_t oldest_slot_{};

          public:
            /// @brief Read a feature and its logical slots. The iterator owns the projected entry.
            struct SConstIterator
            {
                using value_type = std::pair<IDType, std::vector<uint32_t>>;
                using difference_type = std::ptrdiff_t;
                using iterator_category = std::input_iterator_tag;

                /// @brief Position in the membership map.
                typename Members::const_iterator position;

                /// @brief Physical slot of the oldest frame when the iterator was made.
                uint32_t front{};

                /// @brief Feature and logical slots, projected on dereference.
                mutable std::optional<value_type> entry{};

                /// @brief Compare the map positions.
                auto operator==(const SConstIterator &other) const -> bool
                {
                    return position == other.position;
                }

                /// @brief Advance to the next feature and drop the projected entry.
                auto operator++() -> SConstIterator &
                {
                    ++position;
                    entry.reset();
                    return *this;
                }

                /// @brief Advance to the next feature and return the previous position.
                auto operator++(int) -> SConstIterator
                {
                    const auto previous = *this;
                    ++*this;
                    return previous;
                }

                /// @brief Return the feature with its oldest-first logical slots.
                auto operator*() const -> const value_type &
                {
                    const auto &[feature, membership] = *position;
                    if (!entry || entry->second.size() != membership.count)
                    {
                        entry.emplace(feature, membership.logicalSlots(front));
                    }
                    return *entry;
                }

                /// @brief Access the projected feature and logical slots.
                auto operator->() const -> const value_type *
                {
                    return &operator*();
                }
            };

            /// @brief Look up one feature. Eviction invalidates logical slot iterators.
            auto find(const IDType &id) const -> SConstIterator
            {
                return {memberships_.find(id), oldest_slot_};
            }

            /// @brief Visit the indexed features, projecting one oldest-first list at a time.
            auto begin() const -> SConstIterator
            {
                return {memberships_.begin(), oldest_slot_};
            }

            /// @brief Return the past-the-end iterator for feature lookups and iteration.
            auto end() const -> SConstIterator
            {
                return {memberships_.end(), oldest_slot_};
            }
        };

        /// @brief Frame held by a physical slot and the next slot of its ID bucket.
        struct SFrameBucketEntry
        {
            /// @brief Frame that owns the slot.
            CFrameID id{};

            /// @brief Next physical slot of the same bucket; the newest links to the oldest.
            uint32_t next{};
        };

        /// @brief Link a new frame slot as the newest entry of its ID bucket.
        /// @details Each nonempty bucket is a circular FIFO: its tail holds the newest frame,
        /// whose next link is the oldest. The globally oldest frame is also the oldest of its
        /// bucket, so eviction unlinks it without a search.
        /// @param id Frame identifier that selects the bucket.
        /// @param slot Physical slot of the new frame.
        void appendToFrameBucket(CFrameID id, uint32_t slot)
        {
            auto &tail = bucket_tails_[id.value() % MAX_FRAMES];
            bucket_entries_[slot] = {id, slot};
            if (tail != 0U)
            {
                auto &head = bucket_entries_[tail - 1U].next;
                bucket_entries_[slot].next = head;
                head = slot;
            }
            tail = slot + 1U;
        }

        /// @brief Remove the oldest frame: clear its links from the reverse index, unlink it
        /// from its ID bucket and advance the oldest physical slot.
        void evictOldestFrame()
        {
            auto &oldest = frames_.front();
            auto &index = feature_to_frame_slots_;
            const auto slot = index.oldest_slot_;
            while (!oldest.visible_features.empty())
            {
                const auto it = index.memberships_.find(oldest.visible_features.back());
                it->second.slots.reset(slot);
                if (--it->second.count == 0U)
                {
                    index.memberships_.erase(it);
                }
                oldest.visible_features.pop_back();
            }

            auto &tail = bucket_tails_[oldest.frame_id.value() % MAX_FRAMES];
            if (tail == slot + 1U)
            {
                tail = 0U;
            }
            else
            {
                bucket_entries_[tail - 1U].next = bucket_entries_[slot].next;
            }
            frames_.pop_front();
            index.oldest_slot_ = (slot + 1U) % MAX_FRAMES;
        }

      protected:
        // PROTECTED DATA MEMBERS
        CCircularBuffer<SFrameEntry, MAX_FRAMES> frames_;

        /// @brief Reverse index from each feature to the frames that observe it.
        CFeatureFrameIndex feature_to_frame_slots_;

      private:
        uint32_t window_size_{MAX_FRAMES};

        /// @brief Per ID bucket, the newest physical slot plus one, or zero when empty.
        std::array<uint32_t, MAX_FRAMES> bucket_tails_{};

        /// @brief ID bucket link of each physical slot.
        std::array<SFrameBucketEntry, MAX_FRAMES> bucket_entries_{};
    };

} // namespace slam_primitives
