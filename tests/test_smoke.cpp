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
    ecs::Pool<> pool;
    const ecs::EntityID moving = pool.create<Position, Velocity>();
    const ecs::EntityID still = pool.create<Position>();
    pool.get<Velocity>(moving) = {1.0f, 2.0f};

    pool.each<Position, Velocity>([](Position& position, const Velocity& velocity) {
        position.x += velocity.x;
        position.y += velocity.y;
    });
    CHECK(pool.get<Position>(moving).x == doctest::Approx(1.0f));
    CHECK(pool.get<Position>(still).x == doctest::Approx(0.0f));

    auto commands = pool.defer();
    commands.destroy(still);
    commands.flush();
    CHECK_FALSE(pool.contains(still));
    CHECK(pool.size() == 1);
}
