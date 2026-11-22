#pragma once

// Entity bookkeeping: one slot per entity index, holding the entity's location and generation. Freed indices are
// reused last-in-first-out (their slots are still warm in cache). Replaces the original sparse_vector: the slots are
// a dense array, so lookups need no map and no bitset scan.
//
// The slot type carries the generation itself (a `uint32_t generation` member, managed here), so it can share the
// location's padding: the world's slot is 16 bytes, and random entity lookups touch less memory.

#include <bytee/ecs/config.hpp>
#include <bytee/ecs/entity.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace bytee::ecs::detail {

template <class Slot_>
concept EntitySlot = std::default_initializable<Slot_> && std::copyable<Slot_> && requires(Slot_ slot) {
    { slot.generation } -> std::same_as<uint32_t&>;
};

template <EntitySlot Slot_>
class EntitySlots {
private:
    std::vector<Slot_> slots_;
    std::vector<uint32_t> free_indices_;
    std::size_t alive_ = 0;

public:
    // A new entity whose slot holds `slot` (its generation is set here).
    [[nodiscard]] Entity create(const Slot_& slot) {
        uint32_t index = 0;
        if (!free_indices_.empty()) {
            index = free_indices_.back();
            free_indices_.pop_back();
        } else {
            BYTEE_ECS_ASSERT(slots_.size() < Entity::k_invalid_index, "EntitySlots: out of entity indices");
            index = static_cast<uint32_t>(slots_.size());
            slots_.emplace_back();
        }
        Slot_& stored = slots_[index];
        const uint32_t generation = stored.generation + 1; // even -> odd: alive (wraps after 2^31 reuses of an index)
        stored = slot;
        stored.generation = generation;
        ++alive_;
        return Entity{.index = index, .generation = generation};
    }

    void destroy(Entity entity) {
        BYTEE_ECS_ASSERT(contains(entity), "EntitySlots::destroy: entity ({}, {}) is not alive", entity.index,
                         entity.generation);
        Slot_& stored = slots_[entity.index];
        const uint32_t generation = stored.generation + 1; // odd -> even: dead; handles to it are now stale
        stored = Slot_{};
        stored.generation = generation;
        free_indices_.push_back(entity.index);
        --alive_;
    }

    [[nodiscard]] bool contains(Entity entity) const noexcept {
        return entity.index < slots_.size() && slots_[entity.index].generation == entity.generation &&
               (entity.generation & 1u) != 0;
    }

    // The entity's slot. Callers may change everything but `generation`.
    [[nodiscard]] Slot_& location(Entity entity) {
        BYTEE_ECS_ASSERT(contains(entity), "invalid or destroyed entity ({}, {})", entity.index, entity.generation);
        return slots_[entity.index];
    }

    [[nodiscard]] const Slot_& location(Entity entity) const {
        BYTEE_ECS_ASSERT(contains(entity), "invalid or destroyed entity ({}, {})", entity.index, entity.generation);
        return slots_[entity.index];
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
