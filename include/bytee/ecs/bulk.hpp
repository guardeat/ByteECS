#pragma once

// The same structural change for many entities at once: one archetype lookup per source archetype, and room reserved
// up front, instead of per-entity work.
//
//     auto bulk = world.bulk();
//     const std::vector<Entity> bullets = bulk.create<Position, Velocity>(1000);
//     bulk.attach<Lifetime>(bullets, Lifetime{2.0f});
//     const std::vector<Entity> more = bulk.copy(world, bullets);
//
// Entities that already have (attach) or lack (detach) the component are skipped (asserted in Debug).

#include <bytee/ecs/component_info.hpp>
#include <bytee/ecs/config.hpp>
#include <bytee/ecs/entity.hpp>
#include <bytee/ecs/entity_map.hpp>
#include <bytee/ecs/type_id.hpp>

#include <concepts>
#include <cstddef>
#include <memory>
#include <span>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bytee::ecs {

template <class World_>
class Bulk {
private:
    using ArchetypeType = typename World_::ArchetypeType;

    World_* world_ = nullptr;

public:
    explicit Bulk(World_& world) noexcept
        : world_(&world) {}

    // `count` new entities with default-constructed `Components_`.
    template <Component... Components_>
        requires(std::default_initializable<Components_> && ...) && (!(std::same_as<Components_, Entity> || ...))
    [[nodiscard]] std::vector<Entity> create(std::size_t count) {
        world_->assert_not_iterating();
        const TypeId signature[] = {type_id_v<Entity>, type_id_v<Components_>...};
        ArchetypeType* archetype = world_->find_or_create(
            signature, [this] { return make_archetype<Components_...>(world_->get_allocator()); });
        world_->reserve(world_->size() + count);
        archetype->reserve(archetype->size() + count);
        std::vector<Entity> entities;
        entities.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            entities.push_back(world_->spawn(archetype));
        }
        return entities;
    }

    // A copy of each of `entities` with all its components, in the same order, from `source`: another world or this
    // one. Components that hold entities can follow to the copies (see EntityMap). The entities are alive and every
    // component can be copied (asserted; see World::find_uncopyable()).
    [[nodiscard]] std::vector<Entity> copy(const World_& source, std::span<const Entity> entities) {
        world_->assert_not_iterating();
        // No reserve() on the world: it grows to the exact size, which is quadratic over many small copies.
        std::vector<Entity> copies;
        copies.reserve(entities.size());
        for (const Entity entity : entities) {
            const auto& from = source.location(entity);
            ArchetypeType* archetype = world_->find_or_create(
                from.archetype->signature(), [&] { return from.archetype->clone_empty(world_->get_allocator()); });
            copies.push_back(world_->spawn_copy(archetype, *from.archetype, from.row));
        }
        const EntityMap map{entities, copies, &source == world_};
        for (const Entity copy : copies) {
            const auto& location = world_->location(copy);
            location.archetype->remap_entities(location.row, map);
        }
        return copies;
    }

    // Adds a default-constructed `Component_` to each entity.
    template <Component Component_>
        requires std::default_initializable<Component_> && (!std::same_as<Component_, Entity>)
    void attach(std::span<const Entity> entities) {
        emplace_with<Component_>(entities, [] { return Component_{}; });
    }

    // Adds a copy of `value` to each entity.
    template <Component Component_>
        requires std::copy_constructible<Component_> && (!std::same_as<Component_, Entity>)
    void attach(std::span<const Entity> entities, const Component_& value) {
        emplace_with<Component_>(entities, [&value] { return value; });
    }

    // Adds `Component_` to each entity, constructed from `make()` or `make(entity)`.
    template <Component Component_, class Make_>
        requires(!std::same_as<Component_, Entity>) &&
                (std::is_invocable_r_v<Component_, Make_&, Entity> || std::is_invocable_r_v<Component_, Make_&>)
    void emplace_with(std::span<const Entity> entities, Make_&& make) {
        world_->assert_not_iterating();
        for (auto& [source, group] : group_by_archetype(entities)) {
            if (source->template contains<Component_>()) {
                BYTEE_ECS_ASSERT(false, "Bulk: {} entities already have {}", group.size(), type_name<Component_>());
                continue;
            }
            ArchetypeType* destination = world_->with_component(source, component_info_v<Component_>);
            destination->reserve(destination->size() + group.size());
            for (const Entity entity : group) {
                auto& location = world_->location(entity);
                world_->relocate(entity, location, destination, type_id_v<Component_>);
                auto* slot = reinterpret_cast<Component_*>(
                    location.archetype->raw_column(type_id_v<Component_>).slot(location.row));
                if constexpr (std::is_invocable_r_v<Component_, Make_&, Entity>) {
                    std::construct_at(slot, make(entity));
                } else {
                    std::construct_at(slot, make());
                }
            }
        }
    }

    // Removes `Component_` from each entity.
    template <Component Component_>
        requires(!std::same_as<Component_, Entity>)
    void detach(std::span<const Entity> entities) {
        world_->assert_not_iterating();
        for (auto& [source, group] : group_by_archetype(entities)) {
            if (!source->template contains<Component_>()) {
                BYTEE_ECS_ASSERT(false, "Bulk: {} entities have no {}", group.size(), type_name<Component_>());
                continue;
            }
            ArchetypeType* destination = world_->without_component(source, type_id_v<Component_>);
            destination->reserve(destination->size() + group.size());
            for (const Entity entity : group) {
                world_->relocate(entity, world_->location(entity), destination);
            }
        }
    }

    void destroy(std::span<const Entity> entities) {
        for (const Entity entity : entities) {
            world_->destroy(entity);
        }
    }

private:
    // Entities grouped by their current archetype (one destination lookup per group).
    [[nodiscard]] std::unordered_map<ArchetypeType*, std::vector<Entity>>
    group_by_archetype(std::span<const Entity> entities) {
        std::unordered_map<ArchetypeType*, std::vector<Entity>> groups;
        for (const Entity entity : entities) {
            groups[world_->location(entity).archetype].push_back(entity);
        }
        return groups;
    }
};

} // namespace bytee::ecs
