// Generational entity slots: creation, destruction, index reuse and stale-handle detection.

#include <bytee/ecs/detail/entity_slots.hpp>

#include <doctest/doctest.h>

#include <cstdint>
#include <unordered_set>

namespace ecs = bytee::ecs;

namespace {

struct Slot {
    int value = 0;
    uint32_t generation = 0;
};

using Slots = ecs::detail::EntitySlots<Slot>;

} // namespace

TEST_CASE("Entities get distinct indices, odd generations and their location back") {
    Slots slots;
    const ecs::Entity a = slots.create(Slot{.value = 10});
    const ecs::Entity b = slots.create(Slot{.value = 20});
    CHECK(a.index != b.index);
    CHECK((a.generation & 1u) == 1u);
    CHECK(slots.contains(a));
    CHECK(slots.location(a).value == 10);
    CHECK(slots.location(b).value == 20);
    slots.location(a).value = 11;
    CHECK(slots.location(a).value == 11);
    CHECK(slots.size() == 2);
}

TEST_CASE("A destroyed entity's handle stays invalid when its index is reused") {
    Slots slots;
    const ecs::Entity old = slots.create(Slot{.value = 1});
    slots.destroy(old);
    CHECK_FALSE(slots.contains(old));
    CHECK(slots.empty());

    const ecs::Entity reused = slots.create(Slot{.value = 2});
    CHECK(reused.index == old.index); // the freed index is reused ...
    CHECK(reused.generation != old.generation);
    CHECK_FALSE(slots.contains(old)); // ... but the old handle does not name the new entity
    CHECK(slots.contains(reused));
}

TEST_CASE("Freed indices are reused last in, first out") {
    Slots slots;
    const ecs::Entity a = slots.create(Slot{.value = 0});
    const ecs::Entity b = slots.create(Slot{.value = 0});
    static_cast<void>(slots.create(Slot{.value = 0}));
    slots.destroy(a);
    slots.destroy(b);
    CHECK(slots.create(Slot{.value = 0}).index == b.index);
    CHECK(slots.create(Slot{.value = 0}).index == a.index);
}

TEST_CASE("Invalid handles are never contained") {
    Slots slots;
    CHECK_FALSE(slots.contains(ecs::Entity{}));
    const ecs::Entity entity = slots.create(Slot{.value = 0});
    CHECK_FALSE(slots.contains(ecs::Entity{.index = entity.index, .generation = 0}));
    CHECK_FALSE(slots.contains(ecs::Entity{.index = entity.index + 1, .generation = 1}));
    CHECK_FALSE(ecs::Entity{}.is_valid());
    CHECK(entity.is_valid());
}

TEST_CASE("Many create / destroy cycles keep handles unique") {
    Slots slots;
    std::unordered_set<ecs::Entity> seen;
    for (int round = 0; round < 1000; ++round) {
        const ecs::Entity entity = slots.create(Slot{.value = round});
        CHECK(seen.insert(entity).second);
        slots.destroy(entity);
    }
    CHECK(slots.empty());
}
