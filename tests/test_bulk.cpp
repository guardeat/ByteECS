// Bulk operations: many entities created, changed and destroyed at once.

#include "support/lifetime.hpp"

#include <bytee/ecs/world.hpp>

#include <doctest/doctest.h>

#include <vector>

namespace ecs = bytee::ecs;
using ecs::tests::Tracked;

namespace {

struct Position {
    float x = 0.0f;
};

struct Velocity {
    float x = 0.0f;
};

struct Lifetime {
    float seconds = 0.0f;
};

} // namespace

TEST_CASE("Bulk creation, attach, emplace_with, detach and destroy") {
    ecs::World world;
    auto bulk = world.bulk();
    const std::vector<ecs::Entity> bullets = bulk.create<Position>(1000);
    CHECK(world.size() == 1000);

    bulk.attach<Lifetime>(bullets, Lifetime{2.0f});
    bulk.emplace_with<Velocity>(bullets, [](ecs::Entity entity) { return Velocity{static_cast<float>(entity.index)}; });
    for (const ecs::Entity bullet : bullets) {
        CHECK(world.get<Lifetime>(bullet).seconds == doctest::Approx(2.0f));
        CHECK(world.get<Velocity>(bullet).x == doctest::Approx(static_cast<float>(bullet.index)));
    }
    CHECK(world.query<Position, Velocity, Lifetime>().archetype_count() == 1);

    bulk.detach<Lifetime>(bullets);
    CHECK(world.query<Lifetime>().empty());
    CHECK(world.query<Position, Velocity>().size() == 1000);

    bulk.destroy(bullets);
    CHECK(world.empty());
}

TEST_CASE("Bulk changes group entities from different archetypes") {
    ecs::World world;
    std::vector<ecs::Entity> mixed;
    for (int i = 0; i < 30; ++i) {
        mixed.push_back(i % 2 == 0 ? world.create<Position>() : world.create<Position, Velocity>());
    }
    world.bulk().attach<Lifetime>(mixed);
    CHECK(world.query<Lifetime>().size() == 30);
    CHECK(world.query<Lifetime>().archetype_count() == 2);
    for (const ecs::Entity entity : mixed) {
        CHECK(world.has<Position>(entity));
    }
}

TEST_CASE("Bulk-attached non-trivial components are copied once per entity and destroyed once") {
    Tracked::reset();
    {
        ecs::World world;
        auto bulk = world.bulk();
        const std::vector<ecs::Entity> entities = bulk.create<Position>(50);
        bulk.attach(entities, Tracked{"shared initial value that needs the heap"});
        CHECK(Tracked::counts().alive == 50);
        CHECK(world.get<Tracked>(entities[49]).value() == "shared initial value that needs the heap");
        bulk.detach<Tracked>(entities);
        CHECK(Tracked::counts().alive == 0);
        bulk.attach<Tracked>(entities);
        CHECK(Tracked::counts().alive == 50);
    }
    CHECK(Tracked::counts().alive == 0);
}
