// Deferred commands: recording during iteration, flush order, skipped commands, value lifetimes, payload storage.

#include "support/lifetime.hpp"

#include <bytee/ecs/detail/payload_arena.hpp>
#include <bytee/ecs/world.hpp>

#include <doctest/doctest.h>

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace ecs = bytee::ecs;
using ecs::tests::Tracked;

namespace {

struct Health {
    int points = 100;
};

struct Burning {};

struct alignas(128) Wide {
    int value = 0;
};

} // namespace

TEST_CASE("Commands recorded during each() apply at flush()") {
    ecs::World world;
    std::vector<ecs::Entity> entities;
    for (int i = 0; i < 6; ++i) {
        entities.push_back(world.create<Health>());
        world.get<Health>(entities.back()).points = i * 10;
    }
    auto commands = world.commands();
    world.each<ecs::Entity, const Health>([&commands](ecs::Entity entity, const Health& health) {
        if (health.points < 20) {
            commands.destroy(entity);
        } else if (health.points < 40) {
            commands.attach<Burning>(entity);
        }
    });
    CHECK(world.size() == 6); // nothing applied yet
    CHECK(commands.size() == 4);

    world.flush();
    CHECK(world.size() == 4);
    CHECK_FALSE(world.contains(entities[0]));
    CHECK(world.has<Burning>(entities[2]));
    CHECK_FALSE(world.has<Burning>(entities[4]));
    CHECK(commands.empty());
}

TEST_CASE("flush applies detaches, then attaches, then destroys") {
    ecs::World world;
    const ecs::Entity entity = world.create<Health>();
    auto commands = world.commands();
    commands.attach<Burning>(entity);
    commands.detach<Health>(entity);
    world.flush();
    CHECK(world.has<Burning>(entity));
    CHECK_FALSE(world.has<Health>(entity));

    commands.destroy(entity);
    commands.attach(entity, Health{5}); // applied before the destroy, then destroyed with the entity
    world.flush();
    CHECK_FALSE(world.contains(entity));
}

TEST_CASE("Recorded values are moved in once, or destroyed when their command is skipped") {
    Tracked::reset();
    {
        ecs::World world;
        const ecs::Entity alive = world.create();
        const ecs::Entity dead = world.create();
        auto commands = world.commands();
        commands.emplace<Tracked>(alive, "kept, long enough to live on the heap");
        commands.emplace<Tracked>(alive, "second attach of the same type: skipped");
        commands.emplace<Tracked>(dead, "for a dead entity: skipped");
        world.destroy(dead);
        CHECK(Tracked::counts().alive == 3);

        world.flush();
        CHECK(world.get<Tracked>(alive).value() == "kept, long enough to live on the heap");
        CHECK(Tracked::counts().alive == 1); // the skipped values are destroyed

        commands.emplace<Tracked>(alive, "recorded, then cleared");
        commands.clear();
        commands.emplace<Tracked>(world.create(), "never flushed: destroyed with the world");
        CHECK(Tracked::counts().alive == 2);
    }
    CHECK(Tracked::counts().alive == 0);
    CHECK(Tracked::counts().constructed == Tracked::counts().destroyed);
}

TEST_CASE("Many recorded values survive until flush, across payload blocks") {
    ecs::World world;
    std::vector<ecs::Entity> entities;
    auto commands = world.commands();
    for (int i = 0; i < 2000; ++i) { // well over one 16 KiB payload block
        entities.push_back(world.create());
        commands.emplace<std::string>(entities.back(), "value " + std::to_string(i)); // short: SSO strings too
    }
    world.flush();
    for (std::size_t i = 0; i < entities.size(); ++i) {
        CHECK(world.get<std::string>(entities[i]) == "value " + std::to_string(i));
    }
}

TEST_CASE("Over-aligned values are recorded and stored aligned") {
    ecs::World world;
    const ecs::Entity entity = world.create();
    world.commands().attach(entity, Wide{7});
    world.flush();
    CHECK(world.get<Wide>(entity).value == 7);
    CHECK(reinterpret_cast<std::uintptr_t>(&world.get<Wide>(entity)) % 128 == 0);
}

TEST_CASE("The payload arena hands out aligned, non-overlapping, stable storage and reuses it") {
    ecs::detail::PayloadArena arena;
    std::set<std::uintptr_t> starts;
    std::byte* first = nullptr;
    for (int i = 0; i < 3000; ++i) {
        const std::size_t alignment = std::size_t{1} << (i % 7); // 1 .. 64
        std::byte* storage = arena.allocate(24, alignment);
        const auto address = reinterpret_cast<std::uintptr_t>(storage);
        CHECK(address % alignment == 0);
        CHECK(starts.insert(address).second);
        if (first == nullptr) {
            first = storage;
        }
    }
    CHECK(reinterpret_cast<std::uintptr_t>(arena.allocate(8, 256)) % 256 == 0);     // oversized alignment
    CHECK(reinterpret_cast<std::uintptr_t>(arena.allocate(64 * 1024, 8)) % 8 == 0); // larger than a block
    arena.clear();
    CHECK(arena.allocate(24, 1) == first); // blocks are reused
}
