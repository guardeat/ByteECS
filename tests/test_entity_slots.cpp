// Generational entity slots: creation, destruction, index reuse and stale-handle detection.

#include <bytee/ecs/detail/entity_slots.hpp>

#include <doctest/doctest.h>

#include <unordered_set>

namespace ecs = bytee::ecs;

TEST_CASE("Entities get distinct indices, odd generations and their location back") {
    ecs::detail::EntitySlots<int> slots;
    const ecs::Entity a = slots.create(10);
    const ecs::Entity b = slots.create(20);
    CHECK(a.index != b.index);
    CHECK((a.generation & 1u) == 1u);
    CHECK(slots.contains(a));
    CHECK(slots.location(a) == 10);
    CHECK(slots.location(b) == 20);
    slots.location(a) = 11;
    CHECK(slots.location(a) == 11);
    CHECK(slots.size() == 2);
}

TEST_CASE("A destroyed entity's handle stays invalid when its index is reused") {
    ecs::detail::EntitySlots<int> slots;
    const ecs::Entity old = slots.create(1);
    slots.destroy(old);
    CHECK_FALSE(slots.contains(old));
    CHECK(slots.empty());

    const ecs::Entity reused = slots.create(2);
    CHECK(reused.index == old.index); // the freed index is reused ...
    CHECK(reused.generation != old.generation);
    CHECK_FALSE(slots.contains(old)); // ... but the old handle does not name the new entity
    CHECK(slots.contains(reused));
}

TEST_CASE("Freed indices are reused last in, first out") {
    ecs::detail::EntitySlots<int> slots;
    const ecs::Entity a = slots.create(0);
    const ecs::Entity b = slots.create(0);
    static_cast<void>(slots.create(0));
    slots.destroy(a);
    slots.destroy(b);
    CHECK(slots.create(0).index == b.index);
    CHECK(slots.create(0).index == a.index);
}

TEST_CASE("Invalid handles are never contained") {
    ecs::detail::EntitySlots<int> slots;
    CHECK_FALSE(slots.contains(ecs::Entity{}));
    const ecs::Entity entity = slots.create(0);
    CHECK_FALSE(slots.contains(ecs::Entity{.index = entity.index, .generation = 0}));
    CHECK_FALSE(slots.contains(ecs::Entity{.index = entity.index + 1, .generation = 1}));
    CHECK_FALSE(ecs::Entity{}.is_valid());
    CHECK(entity.is_valid());
}

TEST_CASE("Many create / destroy cycles keep handles unique") {
    ecs::detail::EntitySlots<int> slots;
    std::unordered_set<ecs::Entity> seen;
    for (int round = 0; round < 1000; ++round) {
        const ecs::Entity entity = slots.create(round);
        CHECK(seen.insert(entity).second);
        slots.destroy(entity);
    }
    CHECK(slots.empty());
}
