#pragma once

// Entity handle: a slot index plus the slot's generation when the entity was created. Destroying an entity bumps the
// generation, so an old handle never refers to a later entity that reuses the slot.

#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace bytee::ecs {

struct Entity {
    static constexpr uint32_t k_invalid_index = ~0u;

    uint32_t index = k_invalid_index;
    uint32_t generation = 0; // odd while the entity is alive; 0 never names an entity

    [[nodiscard]] constexpr bool is_valid() const noexcept { return index != k_invalid_index; }

    friend constexpr bool operator==(const Entity&, const Entity&) noexcept = default;
    friend constexpr auto operator<=>(const Entity&, const Entity&) noexcept = default;
};

static_assert(sizeof(Entity) == 8);

} // namespace bytee::ecs

template <>
struct std::hash<::bytee::ecs::Entity> {
    [[nodiscard]] std::size_t operator()(const ::bytee::ecs::Entity& entity) const noexcept {
        return std::hash<uint64_t>{}((uint64_t{entity.generation} << 32) | entity.index);
    }
};
