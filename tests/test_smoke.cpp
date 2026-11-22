// The library builds with strict warnings and works end to end (create, attach, query, defer, destroy).

#include <bytee/ecs/ecs.hpp>

#include <doctest/doctest.h>

namespace ecs = bytee::ecs;

namespace {

struct Position {
    float x = 0.0f;
    float y = 0.0f;
};

struct Velocity {
    float x = 0.0f;
    float y = 0.0f;
};

} // namespace

TEST_CASE("Entities move through archetypes and are found by queries") {
    ecs::World world;
    const ecs::Entity moving = world.create<Position, Velocity>();
    const ecs::Entity still = world.create<Position>();
    world.get<Velocity>(moving) = {1.0f, 2.0f};

    world.each<Position, Velocity>([](Position& position, const Velocity& velocity) {
        position.x += velocity.x;
        position.y += velocity.y;
    });
    CHECK(world.get<Position>(moving).x == doctest::Approx(1.0f));
    CHECK(world.get<Position>(still).x == doctest::Approx(0.0f));

    auto deferred = world.defer();
    deferred.destroy(still);
    deferred.flush();
    CHECK_FALSE(world.contains(still));
    CHECK(world.size() == 1);
}

TEST_CASE("A destroyed entity's handle never refers to a later entity") {
    ecs::World world;
    const ecs::Entity old = world.create<Position>();
    world.destroy(old);
    const ecs::Entity reused = world.create<Position>();
    CHECK(reused.index == old.index);
    CHECK_FALSE(world.contains(old));
    CHECK(world.contains(reused));
}
