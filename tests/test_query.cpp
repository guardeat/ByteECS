// Queries: matching archetypes, filters, each, range-for, read-only access.

#include <bytee/ecs/world.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <type_traits>
#include <utility>
#include <vector>

namespace ecs = bytee::ecs;

namespace {

struct Position {
    float x = 0.0f;
};

struct Velocity {
    float x = 0.0f;
};

struct Frozen {};

// Three archetypes: {Position}, {Position, Velocity}, {Position, Velocity, Frozen}.
struct Scene {
    ecs::World world;
    std::vector<ecs::Entity> still;
    std::vector<ecs::Entity> moving;
    std::vector<ecs::Entity> frozen;

    Scene() {
        for (int i = 0; i < 3; ++i) {
            still.push_back(world.create<Position>());
            moving.push_back(world.create<Position, Velocity>());
            world.get<Velocity>(moving.back()).x = 1.0f;
            frozen.push_back(world.create<Position, Velocity, Frozen>());
            world.get<Velocity>(frozen.back()).x = 1.0f;
        }
    }
};

template <class Query_, class Function_>
concept CanEach = requires(const Query_& query, Function_ function) { query.each(function); };

} // namespace

TEST_CASE("each visits every entity with all requested components") {
    Scene scene;
    scene.world.each<Position, const Velocity>(
        [](Position& position, const Velocity& velocity) { position.x += velocity.x; });
    for (const ecs::Entity entity : scene.moving) {
        CHECK(scene.world.get<Position>(entity).x == doctest::Approx(1.0f));
    }
    for (const ecs::Entity entity : scene.still) {
        CHECK(scene.world.get<Position>(entity).x == doctest::Approx(0.0f));
    }
    CHECK(scene.world.query<Position>().size() == 9);
    CHECK(scene.world.query<Velocity>().size() == 6);
    CHECK(scene.world.query<Position>().archetype_count() == 3);
}

TEST_CASE("with and without filter archetypes") {
    Scene scene;
    CHECK(scene.world.query<Position>().without<Velocity>().size() == 3);
    CHECK(scene.world.query<Position>().with<Frozen>().size() == 3);
    CHECK(scene.world.query<Velocity>().without<Frozen>().size() == 3);

    const auto all = scene.world.query<Position>();
    const auto filtered = all.without<Frozen>(); // filtering a named query copies it
    CHECK(all.size() == 9);
    CHECK(filtered.size() == 6);
}

TEST_CASE("Range-for yields references, including the entity") {
    Scene scene;
    std::vector<ecs::Entity> seen;
    for (auto [entity, velocity] : scene.world.query<ecs::Entity, Velocity>().without<Frozen>()) {
        velocity.x = 5.0f;
        seen.push_back(entity);
    }
    std::ranges::sort(seen);
    std::vector<ecs::Entity> expected = scene.moving;
    std::ranges::sort(expected);
    CHECK(seen == expected);
    CHECK(scene.world.get<Velocity>(scene.moving[0]).x == doctest::Approx(5.0f));
    CHECK(scene.world.get<Velocity>(scene.frozen[0]).x == doctest::Approx(1.0f));
}

TEST_CASE("Queries without matches, and archetypes that became empty, iterate nothing") {
    ecs::World world;
    CHECK(world.query<Position>().empty());
    CHECK(world.query<Position>().begin() == world.query<Position>().end());

    const ecs::Entity entity = world.create<Position>();
    world.destroy(entity); // the archetype exists but is empty
    int visits = 0;
    world.each<Position>([&visits](Position&) { ++visits; });
    for ([[maybe_unused]] auto row : world.query<Position>()) {
        ++visits;
    }
    CHECK(visits == 0);
}

TEST_CASE("const T and const worlds give read-only access") {
    Scene scene;
    using ReadOnly = decltype(scene.world.query<const Velocity>());
    static_assert(CanEach<ReadOnly, void (*)(const Velocity&)>);
    static_assert(!CanEach<ReadOnly, void (*)(Velocity&)>); // cannot bind a mutable reference

    const ecs::World& readonly = scene.world;
    float sum = 0.0f;
    readonly.each<Velocity>([&sum](const Velocity& velocity) { sum += velocity.x; });
    CHECK(sum == doctest::Approx(6.0f));
    for (auto [position] : readonly.query<Position>()) {
        static_assert(std::is_same_v<decltype(position), const Position&>);
    }
}
