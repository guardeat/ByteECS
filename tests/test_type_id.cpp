// Compile-time type names, type ids and the FNV-1a hash behind them.

#include <bytee/ecs/type_id.hpp>

#include <doctest/doctest.h>

#include <cstdint>

namespace game {

struct Position {};
struct Velocity {};

template <class Value_>
struct Box {};

enum class Team { Red, Blue };

} // namespace game

namespace ecs = bytee::ecs;

// Known FNV-1a test vectors.
static_assert(ecs::detail::fnv1a<uint64_t>("") == 0xcbf29ce484222325ull);
static_assert(ecs::detail::fnv1a<uint64_t>("a") == 0xaf63dc4c8601ec8cull);
static_assert(ecs::detail::fnv1a<uint32_t>("") == 0x811c9dc5u);
static_assert(ecs::detail::fnv1a<uint32_t>("a") == 0xe40c292cu);

// Names are fully qualified, without struct / class / enum keywords.
static_assert(ecs::type_name<game::Position>() == "game::Position");
static_assert(ecs::type_name<game::Team>() == "game::Team");
static_assert(ecs::type_name<int>() == "int");

// Ids differ per type, are compile-time constants and ignore const / references.
static_assert(ecs::type_id_v<game::Position> != ecs::type_id_v<game::Velocity>);
static_assert(ecs::type_id_v<game::Box<int>> != ecs::type_id_v<game::Box<float>>);
static_assert(ecs::type_id_v<const game::Position> == ecs::type_id_v<game::Position>);
static_assert(ecs::type_id_v<game::Position&> == ecs::type_id_v<game::Position>);
static_assert(ecs::type_id_v<const game::Position&> == ecs::type_id_v<game::Position>);

TEST_CASE("Type ids are usable at run time and match the hash of the type name") {
    CHECK(ecs::type_id_v<game::Position> == ecs::detail::fnv1a<uint64_t>("game::Position"));
    CHECK(ecs::type_name<game::Box<int>>().find("game::Box<int>") == 0);
}
