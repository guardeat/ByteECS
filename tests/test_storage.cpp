// Component info, columns and archetypes: lifetimes, alignment, relocation, views.

#include "support/lifetime.hpp"

#include <bytee/ecs/archetype.hpp>

#include <doctest/doctest.h>

#include <cstdint>
#include <memory>
#include <string>

namespace ecs = bytee::ecs;
using ecs::tests::Tracked;

namespace {

struct Position {
    float x = 0.0f;
    float y = 0.0f;
};

struct alignas(64) CacheLine {
    float values[4] = {};
};

struct NeedsValue {
    explicit NeedsValue(int value_)
        : value(value_) {}
    int value;
};

ecs::Entity entity(uint32_t index) {
    return ecs::Entity{.index = index, .generation = 1};
}

} // namespace

TEST_CASE("Component info marks trivial operations with null functions") {
    constexpr ecs::ComponentInfo position = ecs::component_info_v<Position>;
    CHECK(position.size == sizeof(Position));
    CHECK(position.copy_construct == nullptr);
    CHECK(position.move_construct == nullptr);
    CHECK(position.destroy == nullptr);
    CHECK(position.is_copyable());
    CHECK(position.is_default_constructible());

    constexpr ecs::ComponentInfo text = ecs::component_info_v<std::string>;
    CHECK(text.copy_construct != nullptr);
    CHECK(text.move_construct != nullptr);
    CHECK(text.destroy != nullptr);
    CHECK(text.default_construct != nullptr);

    constexpr ecs::ComponentInfo owner = ecs::component_info_v<std::unique_ptr<int>>;
    CHECK_FALSE(owner.is_copyable());
    CHECK(owner.move_construct != nullptr);

    constexpr ecs::ComponentInfo needs_value = ecs::component_info_v<NeedsValue>;
    CHECK_FALSE(needs_value.is_default_constructible());
    CHECK(ecs::component_info_v<CacheLine>.alignment == 64);
}

TEST_CASE("Rows hold their components; swap_remove moves the last row into the gap") {
    Tracked::reset();
    {
        auto archetype = ecs::make_archetype<Position, Tracked>();
        for (uint32_t i = 0; i < 5; ++i) {
            const std::size_t row = archetype.push(entity(i));
            archetype.at<Position>(row).x = static_cast<float>(i);
        }
        CHECK(archetype.size() == 5);
        CHECK(Tracked::counts().alive == 5);

        const ecs::Entity moved = archetype.swap_remove(1);
        CHECK(moved == entity(4));
        CHECK(archetype.size() == 4);
        CHECK(archetype.entities()[1] == entity(4));
        CHECK(archetype.at<Position>(1).x == doctest::Approx(4.0f));
        CHECK(Tracked::counts().alive == 4);

        CHECK(archetype.swap_remove(3) == entity(3)); // removing the last row moves nothing
        CHECK(Tracked::counts().alive == 3);
    }
    CHECK(Tracked::counts().alive == 0); // the archetype destroyed everything it held
}

TEST_CASE("Growing keeps non-trivial components intact") {
    Tracked::reset();
    {
        auto archetype = ecs::make_archetype<Tracked>();
        for (uint32_t i = 0; i < 100; ++i) { // several reallocations
            archetype.push(entity(i));
            archetype.at<Tracked>(i) = Tracked{"component number " + std::to_string(i) + " with a long name"};
        }
        for (uint32_t i = 0; i < 100; ++i) {
            CHECK(archetype.at<Tracked>(i).value() == "component number " + std::to_string(i) + " with a long name");
        }
        CHECK(Tracked::counts().alive == 100);
    }
    CHECK(Tracked::counts().alive == 0);
    CHECK(Tracked::counts().constructed == Tracked::counts().destroyed);
}

TEST_CASE("Over-aligned components are stored aligned") {
    auto archetype = ecs::make_archetype<CacheLine, Position>();
    for (uint32_t i = 0; i < 20; ++i) {
        archetype.push(entity(i));
    }
    const auto address = reinterpret_cast<std::uintptr_t>(archetype.column<CacheLine>().data());
    CHECK(address % 64 == 0);
}

TEST_CASE("Migrating moves shared components and default-constructs new ones") {
    Tracked::reset();
    {
        auto source = ecs::make_archetype<Tracked>();
        auto destination = ecs::make_archetype<Tracked, Position>();
        source.push(entity(0));
        source.push(entity(1));
        source.at<Tracked>(0) = Tracked{"first, long enough to be on the heap"};
        source.at<Tracked>(1) = Tracked{"second, long enough to be on the heap"};

        CHECK(source.migrate(0, destination) == entity(1)); // entity 1 now fills row 0 of the source
        CHECK(source.size() == 1);
        CHECK(destination.size() == 1);
        CHECK(destination.entities()[0] == entity(0));
        CHECK(destination.at<Tracked>(0).value() == "first, long enough to be on the heap");
        CHECK(destination.at<Position>(0).x == doctest::Approx(0.0f));
        CHECK(source.at<Tracked>(0).value() == "second, long enough to be on the heap");
        CHECK(Tracked::counts().alive == 2);
    }
    CHECK(Tracked::counts().alive == 0);
}

TEST_CASE("Move-only components can be stored and migrated") {
    auto source = ecs::make_archetype<std::unique_ptr<int>>();
    auto destination = ecs::make_archetype<std::unique_ptr<int>, Position>();
    source.push(entity(0));
    source.at<std::unique_ptr<int>>(0) = std::make_unique<int>(42);
    source.migrate(0, destination);
    REQUIRE(destination.at<std::unique_ptr<int>>(0) != nullptr);
    CHECK(*destination.at<std::unique_ptr<int>>(0) == 42);
}

TEST_CASE("Adding a column to a populated archetype default-constructs it; removing destroys it") {
    Tracked::reset();
    auto archetype = ecs::make_archetype<Position>();
    archetype.push(entity(0));
    archetype.push(entity(1));
    archetype.add<Tracked>();
    CHECK(archetype.contains<Tracked>());
    CHECK(Tracked::counts().alive == 2);
    archetype.remove<Tracked>();
    CHECK_FALSE(archetype.contains<Tracked>());
    CHECK(Tracked::counts().alive == 0);
}

TEST_CASE("clone_empty has the same signature and no rows") {
    auto archetype = ecs::make_archetype<Position, Tracked>();
    archetype.push(entity(0));
    const auto clone = archetype.clone_empty();
    CHECK(clone.size() == 0);
    CHECK(std::ranges::equal(clone.signature(), archetype.signature()));
    CHECK(clone.contains<ecs::Entity>());
}

TEST_CASE("Archetype views iterate rows, read-only through const") {
    auto archetype = ecs::make_archetype<Position>();
    for (uint32_t i = 0; i < 4; ++i) {
        archetype.push(entity(i));
    }
    for (auto [e, position] : archetype.view<ecs::Entity, Position>()) {
        position.x = static_cast<float>(e.index) * 2.0f;
    }
    const auto& readonly = archetype;
    const auto view = readonly.view<Position>();
    CHECK(view.size() == 4);
    CHECK(std::get<0>(view[3]).x == doctest::Approx(6.0f));
    CHECK((view.end() - view.begin()) == 4);
    static_assert(std::is_same_v<decltype(std::get<0>(view[0])), const Position&>);

    const auto mixed = archetype.view<const Position>();
    static_assert(std::is_same_v<decltype(std::get<0>(mixed[0])), const Position&>);
    CHECK(mixed.get<const Position>()[1].x == doctest::Approx(2.0f));
}
