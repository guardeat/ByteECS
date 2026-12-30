// Copying entities within a world and between worlds.

#include <bytee/ecs/ecs.hpp>

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

namespace ecs = bytee::ecs;
using ecs::Entity;

namespace {

struct Position {
    float x = 0.0f;
    float y = 0.0f;
};

struct Name {
    std::string text;
};

struct Target {
    Entity entity;
    void remap_entities(const ecs::EntityMap& copies) { entity = copies(entity); }
};

struct RememberedEntity {
    Entity entity;
};

struct Handle {
    std::unique_ptr<int> value;
};

static_assert(ecs::RemapsEntities<Target> && !ecs::RemapsEntities<RememberedEntity>);

} // namespace

TEST_CASE("Copies have every component and are entities of their own") {
    ecs::World source;
    const Entity original = source.create<Position>();
    source.get<Position>(original) = {1.0f, 2.0f};
    source.emplace<Name>(original, "a name too long for the small string buffer");
    const Entity plain = source.create<>();

    ecs::World other;
    static_cast<void>(other.create<Position>()); // the worlds' entities do not line up
    const std::vector<Entity> copies = other.bulk().copy(source, std::vector{original, plain});
    REQUIRE(copies.size() == 2);
    CHECK(other.size() == 3);
    CHECK(other.get<Position>(copies[0]).y == 2.0f);
    CHECK(other.get<Name>(copies[0]).text == source.get<Name>(original).text);
    CHECK_FALSE(other.has<Position>(copies[1]));

    other.get<Name>(copies[0]).text = "changed";
    CHECK(source.get<Name>(original).text != "changed");
    source.destroy(original);
    CHECK(other.contains(copies[0]));
    CHECK(other.query<Position>().size() == 2);
}

TEST_CASE("Copying within a world survives the storage growing meanwhile") {
    ecs::World world;
    std::vector<Entity> originals;
    for (int i = 0; i < 8; ++i) { // exactly the first capacity of an archetype
        const Entity entity = world.create<Position>();
        world.emplace<Name>(entity, std::string(40, static_cast<char>('a' + i)));
        originals.push_back(entity);
    }
    const std::vector<Entity> copies = world.bulk().copy(world, originals);
    CHECK(world.size() == 16);
    for (std::size_t i = 0; i < copies.size(); ++i) {
        CHECK(copies[i] != originals[i]);
        CHECK(world.get<Name>(copies[i]).text == std::string(40, static_cast<char>('a' + i)));
        CHECK(world.get<Name>(originals[i]).text == world.get<Name>(copies[i]).text);
    }
}

TEST_CASE("References between copied entities follow to the copies") {
    ecs::World source;
    const Entity outsider = source.create<>();
    const Entity a = source.create<>();
    const Entity b = source.create<>();
    const Entity c = source.create<>();
    source.emplace<Target>(a, b); // forward and backward, whatever the order of copying
    source.emplace<Target>(b, a);
    source.emplace<Target>(c, outsider);
    source.emplace<RememberedEntity>(a, b);
    const std::vector<Entity> group{b, a, c};

    SUBCASE("to another world") {
        ecs::World other;
        const std::vector<Entity> padding = other.bulk().create<>(5);
        const std::vector<Entity> copies = other.bulk().copy(source, group);
        CHECK(other.get<Target>(copies[1]).entity == copies[0]);
        CHECK(other.get<Target>(copies[0]).entity == copies[1]);
        CHECK_FALSE(other.get<Target>(copies[2]).entity.is_valid()); // means nothing there
        CHECK(other.get<RememberedEntity>(copies[1]).entity == b);   // did not ask to follow
    }
    SUBCASE("within the world") {
        const std::vector<Entity> copies = source.bulk().copy(source, group);
        CHECK(source.get<Target>(copies[1]).entity == copies[0]);
        CHECK(source.get<Target>(copies[2]).entity == outsider);
    }
    CHECK(source.get<Target>(a).entity == b); // the originals stay as they are
    CHECK(source.get<Target>(b).entity == a);
}

TEST_CASE("find_uncopyable names the component in the way") {
    ecs::World world;
    const Entity entity = world.create<Position, Name>();
    CHECK(world.find_uncopyable(entity) == nullptr);
    world.emplace<Handle>(entity, std::make_unique<int>(1));
    const ecs::ComponentInfo* info = world.find_uncopyable(entity);
    REQUIRE(info != nullptr);
    CHECK(info->id == ecs::type_id_v<Handle>);
    CHECK(info->name.ends_with("Handle"));
}
