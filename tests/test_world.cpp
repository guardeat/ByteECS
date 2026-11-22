// The world: entity lifecycle, components, archetype moves and lifetimes.

#include "support/lifetime.hpp"

#include <bytee/ecs/world.hpp>

#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

namespace ecs = bytee::ecs;
using ecs::tests::Tracked;

namespace {

struct Position {
    float x = 0.0f;
    float y = 0.0f;
};

struct Velocity {
    float x = 0.0f;
    float y = 0.0f;
};

struct Health {
    explicit Health(int points_)
        : points(points_) {}
    int points;
};

template <class World_, class Component_>
concept CanAttachDefault = requires(World_& world, ecs::Entity entity) { world.template attach<Component_>(entity); };

template <class World_, class Component_>
concept CanCreate = requires(World_& world) { world.template create<Component_>(); };

} // namespace

// Components without a default constructor need a value: rejected at compile time, not at run time.
static_assert(CanAttachDefault<ecs::World, Position>);
static_assert(!CanAttachDefault<ecs::World, Health>);
static_assert(!CanCreate<ecs::World, Health>);
static_assert(!CanCreate<ecs::World, ecs::Entity>);

TEST_CASE("Entities are created with default components and destroyed") {
    ecs::World world;
    const ecs::Entity empty = world.create();
    const ecs::Entity moving = world.create<Position, Velocity>();
    CHECK(world.size() == 2);
    CHECK(world.contains(empty));
    CHECK(world.has<Position>(moving));
    CHECK_FALSE(world.has<Position>(empty));
    CHECK(world.get<Velocity>(moving).x == doctest::Approx(0.0f));

    world.destroy(empty);
    CHECK_FALSE(world.contains(empty));
    CHECK(world.size() == 1);
}

TEST_CASE("Attaching and detaching move the entity and keep its other components") {
    ecs::World world;
    const ecs::Entity entity = world.create<Position>();
    world.get<Position>(entity) = {3.0f, 4.0f};

    world.attach<Velocity>(entity, Velocity{1.0f, 2.0f});
    CHECK(world.get<Position>(entity).x == doctest::Approx(3.0f));
    CHECK(world.get<Velocity>(entity).y == doctest::Approx(2.0f));

    Health& health = world.emplace<Health>(entity, 75);
    CHECK(health.points == 75);
    CHECK(world.get<Health>(entity).points == 75);

    world.detach<Velocity>(entity);
    CHECK_FALSE(world.has<Velocity>(entity));
    CHECK(world.get<Position>(entity).y == doctest::Approx(4.0f));
    CHECK(world.get<Health>(entity).points == 75);
}

TEST_CASE("Removing a row updates the entity that moves into its place") {
    ecs::World world;
    std::vector<ecs::Entity> entities;
    for (int i = 0; i < 5; ++i) {
        entities.push_back(world.create<Position>());
        world.get<Position>(entities.back()).x = static_cast<float>(i);
    }
    world.destroy(entities[1]);          // entity 4 moves into row 1
    world.attach<Velocity>(entities[2]); // entity 3 moves into row 2
    for (int i : {0, 2, 3, 4}) {
        CHECK(world.get<Position>(entities[static_cast<std::size_t>(i)]).x == doctest::Approx(static_cast<float>(i)));
    }
}

TEST_CASE("try_get returns null for missing components and dead entities") {
    ecs::World world;
    const ecs::Entity entity = world.create<Position>();
    REQUIRE(world.try_get<Position>(entity) != nullptr);
    CHECK(world.try_get<Velocity>(entity) == nullptr);
    world.destroy(entity);
    CHECK(world.try_get<Position>(entity) == nullptr);
    CHECK(std::as_const(world).try_get<Position>(ecs::Entity{}) == nullptr);
}

TEST_CASE("Stale handles do not reach the entity that reuses their index") {
    ecs::World world;
    const ecs::Entity old = world.create<Position>();
    world.destroy(old);
    const ecs::Entity reused = world.create<Position>();
    CHECK(reused.index == old.index);
    CHECK_FALSE(world.contains(old));
    CHECK(world.try_get<Position>(old) == nullptr);
}

TEST_CASE("Components are destroyed exactly once: on detach, destroy and with the world") {
    Tracked::reset();
    {
        ecs::World world;
        const ecs::Entity a = world.create<Tracked, Position>();
        const ecs::Entity b = world.create<Tracked>();
        world.emplace<std::string>(b, "a string that is long enough to need the heap");
        CHECK(Tracked::counts().alive == 2);
        world.detach<Tracked>(a);
        CHECK(Tracked::counts().alive == 1);
        world.attach<Tracked>(a, Tracked{"attached again with a value"});
        CHECK(world.get<Tracked>(a).value() == "attached again with a value");
        world.destroy(a);
        CHECK(Tracked::counts().alive == 1);

        ecs::World moved = std::move(world); // entities and archetypes move with the world
        CHECK(moved.get<std::string>(b) == "a string that is long enough to need the heap");
        CHECK(Tracked::counts().alive == 1);
    }
    CHECK(Tracked::counts().alive == 0);
    CHECK(Tracked::counts().constructed == Tracked::counts().destroyed);
}

TEST_CASE("Many entities across many archetypes stay consistent") {
    ecs::World world;
    std::vector<ecs::Entity> entities;
    for (int i = 0; i < 1000; ++i) {
        const ecs::Entity entity = world.create<Position>();
        world.get<Position>(entity).x = static_cast<float>(i);
        if (i % 2 == 0) {
            world.attach<Velocity>(entity);
        }
        if (i % 3 == 0) {
            world.emplace<Health>(entity, i);
        }
        entities.push_back(entity);
    }
    for (std::size_t i = 0; i < entities.size(); i += 7) {
        world.destroy(entities[i]);
    }
    for (std::size_t i = 0; i < entities.size(); ++i) {
        if (i % 7 == 0) {
            CHECK_FALSE(world.contains(entities[i]));
            continue;
        }
        CHECK(world.get<Position>(entities[i]).x == doctest::Approx(static_cast<float>(i)));
        CHECK(world.has<Velocity>(entities[i]) == (i % 2 == 0));
        if (i % 3 == 0) {
            CHECK(world.get<Health>(entities[i]).points == static_cast<int>(i));
        }
    }
}
