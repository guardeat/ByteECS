#pragma once

// Entity bookkeeping: one slot per entity index, holding the entity's location and generation. Freed indices are
// reused last-in-first-out (their slots are still warm in cache). Replaces the original sparse_vector: the slots are
// a dense array, so lookups need no map and no bitset scan.

#include <bytee/ecs/config.hpp>
#include <bytee/ecs/entity.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace bytee::ecs::detail {

template <class Location_>
    requires std::default_initializable<Location_> && std::copyable<Location_>
class EntitySlots {
private:
    struct Slot {
        Location_ location;
        uint32_t generation = 0; // odd: alive
    };

    std::vector<Slot> slots_;
    std::vector<uint32_t> free_indices_;
    std::size_t alive_ = 0;

public:
    // A new entity at `location`.
    [[nodiscard]] Entity create(const Location_& location) {
        uint32_t index = 0;
        if (!free_indices_.empty()) {
            index = free_indices_.back();
            free_indices_.pop_back();
        } else {
            BYTEE_ECS_ASSERT(slots_.size() < Entity::k_invalid_index, "EntitySlots: out of entity indices");
            index = static_cast<uint32_t>(slots_.size());
            slots_.emplace_back();
        }
        Slot& slot = slots_[index];
        ++slot.generation; // even -> odd: alive (wraps after 2^31 reuses of one index)
        slot.location = location;
        ++alive_;
        return Entity{.index = index, .generation = slot.generation};
    }

    void destroy(Entity entity) {
        BYTEE_ECS_ASSERT(contains(entity), "EntitySlots::destroy: entity ({}, {}) is not alive", entity.index,
                         entity.generation);
        Slot& slot = slots_[entity.index];
        ++slot.generation; // odd -> even: dead; handles to it are now stale
        slot.location = Location_{};
        free_indices_.push_back(entity.index);
        --alive_;
    }

    [[nodiscard]] bool contains(Entity entity) const noexcept {
        return entity.index < slots_.size() && slots_[entity.index].generation == entity.generation &&
               (entity.generation & 1u) != 0;
    }

    [[nodiscard]] Location_& location(Entity entity) {
        BYTEE_ECS_ASSERT(contains(entity), "invalid or destroyed entity ({}, {})", entity.index, entity.generation);
        return slots_[entity.index].location;
    }

    [[nodiscard]] const Location_& location(Entity entity) const {
        BYTEE_ECS_ASSERT(contains(entity), "invalid or destroyed entity ({}, {})", entity.index, entity.generation);
        return slots_[entity.index].location;
    }

    [[nodiscard]] std::size_t size() const noexcept { return alive_; }
    [[nodiscard]] bool empty() const noexcept { return alive_ == 0; }

    // Room for `count` live entities without reallocating.
    void reserve(std::size_t count) {
        slots_.reserve(count);
        free_indices_.reserve(count);
    }
};

} // namespace bytee::ecs::detail
