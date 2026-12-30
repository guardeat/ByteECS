#pragma once

// The world: every entity and its components. Entities live in archetypes (one per exact component signature);
// attaching or detaching a component moves the entity to the matching archetype.
//
//     bytee::ecs::World world;
//     const bytee::ecs::Entity player = world.create<Position, Velocity>();
//     world.emplace<Health>(player, 100);
//     world.get<Position>(player).x += 1.0f;
//     world.each<Position, const Velocity>([](Position& p, const Velocity& v) { p.x += v.x; });
//
// Not thread-safe for structural changes; concurrent read-only access to a world nobody changes is safe.

#include <bytee/ecs/archetype.hpp>
#include <bytee/ecs/bulk.hpp>
#include <bytee/ecs/component_info.hpp>
#include <bytee/ecs/config.hpp>
#include <bytee/ecs/defer.hpp>
#include <bytee/ecs/detail/entity_slots.hpp>
#include <bytee/ecs/detail/signature_index.hpp>
#include <bytee/ecs/entity.hpp>
#include <bytee/ecs/query.hpp>
#include <bytee/ecs/type_id.hpp>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace bytee::ecs {

template <class Allocator_ = std::allocator<std::byte>>
class BasicWorld {
public:
    using allocator_type = Allocator_;
    using ArchetypeType = Archetype<Allocator_>;

private:
    // An entity's slot: where its components are, plus the generation managed by the entity slots (16 bytes).
    struct Location {
        ArchetypeType* archetype = nullptr;
        uint32_t row = 0;
        uint32_t generation = 0;
    };
    static_assert(sizeof(Location) == 16);

    [[no_unique_address]] Allocator_ allocator_{};
    detail::SignatureIndex<ArchetypeType> archetypes_;
    detail::EntitySlots<Location> entities_;
    detail::DeferQueue deferred_;
    int iterating_ = 0; // > 0 while each() runs: structural changes are not allowed then

public:
    BasicWorld() = default;
    explicit BasicWorld(const Allocator_& allocator)
        : allocator_(allocator) {}

    BasicWorld(const BasicWorld&) = delete;
    BasicWorld& operator=(const BasicWorld&) = delete;
    BasicWorld(BasicWorld&&) noexcept = default; // archetype addresses (held by entity locations) survive moves
    BasicWorld& operator=(BasicWorld&&) noexcept = default;

    [[nodiscard]] Allocator_ get_allocator() const noexcept { return allocator_; }
    [[nodiscard]] std::size_t size() const noexcept { return entities_.size(); }
    [[nodiscard]] bool empty() const noexcept { return entities_.empty(); }
    // True while `entity` is alive (false for destroyed and invalid handles).
    [[nodiscard]] bool contains(Entity entity) const noexcept { return entities_.contains(entity); }
    // Room for `count` entities without reallocating the entity table.
    void reserve(std::size_t count) { entities_.reserve(count); }

    // A new entity with default-constructed `Components_`.
    template <Component... Components_>
        requires(std::default_initializable<Components_> && ...) && (!(std::same_as<Components_, Entity> || ...))
    [[nodiscard]] Entity create() {
        assert_not_iterating();
        const TypeId signature[] = {type_id_v<Entity>, type_id_v<Components_>...};
        return spawn(find_or_create(signature, [this] { return make_archetype<Components_...>(allocator_); }));
    }

    // Destroys the entity and its components; its handle (and every copy of it) becomes stale.
    void destroy(Entity entity) {
        assert_not_iterating();
        Location& location = entities_.location(entity);
        const Entity moved = location.archetype->swap_remove(location.row);
        if (moved != entity) {
            entities_.location(moved).row = location.row;
        }
        entities_.destroy(entity);
    }

    // Adds a default-constructed `Component_`.
    template <Component Component_>
        requires std::default_initializable<Component_> && (!std::same_as<Component_, Entity>)
    Component_& attach(Entity entity) {
        return emplace<Component_>(entity);
    }

    template <Component Component_>
        requires(!std::same_as<Component_, Entity>)
    Component_& attach(Entity entity, Component_ value) {
        return emplace<Component_>(entity, std::move(value));
    }

    // Adds `Component_` constructed in place from `args`. The entity must not have it yet.
    template <Component Component_, class... Args_>
        requires std::constructible_from<Component_, Args_...> && (!std::same_as<Component_, Entity>)
    Component_& emplace(Entity entity, Args_&&... args) {
        assert_not_iterating();
        Location& location = entities_.location(entity);
        BYTEE_ECS_ASSERT(!location.archetype->template contains<Component_>(),
                         "emplace: entity ({}, {}) already has {}", entity.index, entity.generation,
                         type_name<Component_>());
        relocate(entity, location, with_component(location.archetype, component_info_v<Component_>),
                 type_id_v<Component_>);
        Component_* slot =
            reinterpret_cast<Component_*>(location.archetype->raw_column(type_id_v<Component_>).slot(location.row));
        return *std::construct_at(slot, std::forward<Args_>(args)...);
    }

    // Removes `Component_`. The entity must have it.
    template <Component Component_>
        requires(!std::same_as<Component_, Entity>)
    void detach(Entity entity) {
        assert_not_iterating();
        Location& location = entities_.location(entity);
        BYTEE_ECS_ASSERT(location.archetype->template contains<Component_>(), "detach: entity ({}, {}) has no {}",
                         entity.index, entity.generation, type_name<Component_>());
        relocate(entity, location, without_component(location.archetype, type_id_v<Component_>));
    }

    // The entity's `Component_`. The entity must be alive and have it (see try_get()).
    template <Component Component_>
    [[nodiscard]] Component_& get(Entity entity) {
        const Location& location = entities_.location(entity);
        return location.archetype->template at<Component_>(location.row);
    }

    template <Component Component_>
    [[nodiscard]] const Component_& get(Entity entity) const {
        const Location& location = entities_.location(entity);
        return location.archetype->template at<Component_>(location.row);
    }

    // The component, or null if the entity lacks it or is not alive.
    template <Component Component_>
    [[nodiscard]] Component_* try_get(Entity entity) noexcept {
        if (!entities_.contains(entity)) {
            return nullptr;
        }
        const Location& location = entities_.location(entity);
        if (!location.archetype->template contains<Component_>()) {
            return nullptr;
        }
        return &location.archetype->template column<Component_>()[location.row];
    }

    template <Component Component_>
    [[nodiscard]] const Component_* try_get(Entity entity) const noexcept {
        return const_cast<BasicWorld&>(*this).template try_get<Component_>(entity);
    }

    // Whether the entity has `Component_`. The entity must be alive.
    template <class Component_>
    [[nodiscard]] bool has(Entity entity) const {
        return entities_.location(entity).archetype->template contains<Component_>();
    }

    // The first of the entity's component types that cannot be copied (bulk().copy()); null if all can.
    [[nodiscard]] const ComponentInfo* find_uncopyable(Entity entity) const {
        return entities_.location(entity).archetype->find_uncopyable();
    }

    // Every entity that has all `Components_` (see Query). `const T` gives read-only access.
    template <class... Components_>
        requires(sizeof...(Components_) >= 1)
    [[nodiscard]] Query<ArchetypeType, Components_...> query() {
        return Query<ArchetypeType, Components_...>{matching<ArchetypeType, Components_...>(*this)};
    }

    template <class... Components_>
        requires(sizeof...(Components_) >= 1)
    [[nodiscard]] Query<const ArchetypeType, Components_...> query() const {
        return Query<const ArchetypeType, Components_...>{matching<const ArchetypeType, Components_...>(*this)};
    }

    // Calls `function(components...)` for every entity that has all `Components_` (`const T` for read-only).
    // Structural changes inside `function` are not allowed: record them with defer() and flush() afterwards.
    template <class... Components_, class Function_>
    void each(Function_&& function) {
        ++iterating_;
        query<Components_...>().each(std::forward<Function_>(function));
        --iterating_;
    }

    template <class... Components_, class Function_>
    void each(Function_&& function) const {
        query<Components_...>().each(std::forward<Function_>(function));
    }

    // each() on several threads (see Query::parallel_each). Inside `function` nothing may change structurally, not even
    // through defer(), which is for one thread; other entities can be read through a const world.
    template <class... Components_, ParallelLoops Jobs_, class Function_>
    void parallel_each(Jobs_& jobs, std::size_t range_size, Function_&& function) {
        ++iterating_;
        query<Components_...>().parallel_each(jobs, range_size, std::forward<Function_>(function));
        --iterating_;
    }

    // Many structural changes at once (see Bulk).
    [[nodiscard]] Bulk<BasicWorld> bulk() noexcept { return Bulk<BasicWorld>{*this}; }

    // Records structural changes for the next flush(), e.g. while iterating (see Defer).
    [[nodiscard]] Defer<BasicWorld> defer() noexcept { return Defer<BasicWorld>{*this, deferred_}; }

    // Applies the deferred changes: every detach, then every attach, then every destroy (each in recording order).
    // Changes for entities no longer alive, and attaches of components already present, are skipped.
    void flush() {
        assert_not_iterating();
        for (const detail::DeferQueue::Detach& command : deferred_.detaches()) {
            if (!entities_.contains(command.entity)) {
                continue;
            }
            Location& location = entities_.location(command.entity);
            if (location.archetype->contains(command.component)) {
                relocate(command.entity, location, without_component(location.archetype, command.component));
            }
        }
        const auto& attaches = deferred_.attaches();
        for (std::size_t index = 0; index < attaches.size(); ++index) {
            const detail::DeferQueue::Attach& command = attaches[index];
            if (!entities_.contains(command.entity)) {
                continue; // the recorded value is destroyed by clear()
            }
            Location& location = entities_.location(command.entity);
            const ComponentInfo& info = *command.info;
            if (location.archetype->contains(info.id)) {
                continue;
            }
            ArchetypeType* destination = with_component(location.archetype, info);
            if (command.value == nullptr) {
                relocate(command.entity, location, destination); // default-constructs the component
                continue;
            }
            relocate(command.entity, location, destination, info.id);
            std::byte* slot = location.archetype->raw_column(info.id).slot(location.row);
            if (info.move_construct != nullptr) {
                info.move_construct(slot, command.value);
            } else {
                std::memcpy(slot, command.value, info.size);
            }
            if (info.destroy != nullptr) {
                info.destroy(command.value);
            }
            deferred_.consume(index);
        }
        for (const Entity entity : deferred_.destroys()) {
            if (entities_.contains(entity)) {
                destroy(entity);
            }
        }
        deferred_.clear();
    }

private:
    template <class>
    friend class Bulk;

    void assert_not_iterating() const noexcept {
        BYTEE_ECS_ASSERT(iterating_ == 0, "structural change during each(): use defer() and flush() afterwards");
    }

    [[nodiscard]] Location& location(Entity entity) { return entities_.location(entity); }
    [[nodiscard]] const Location& location(Entity entity) const { return entities_.location(entity); }

    template <class Create_>
        requires std::same_as<std::invoke_result_t<Create_&>, ArchetypeType>
    [[nodiscard]] ArchetypeType* find_or_create(std::span<const TypeId> signature, Create_&& create) {
        if (ArchetypeType* existing = archetypes_.find(signature)) {
            return existing;
        }
        return &archetypes_.insert(signature, create());
    }

    // The archetype with `source`'s components plus / minus one.
    [[nodiscard]] ArchetypeType* with_component(ArchetypeType* source, const ComponentInfo& info) {
        std::vector<TypeId> signature(source->signature().begin(), source->signature().end());
        signature.push_back(info.id);
        return find_or_create(signature, [source, &info] {
            ArchetypeType next = source->clone_empty();
            next.add(info);
            return next;
        });
    }

    [[nodiscard]] ArchetypeType* without_component(ArchetypeType* source, TypeId id) {
        std::vector<TypeId> signature(source->signature().begin(), source->signature().end());
        std::erase(signature, id);
        return find_or_create(signature, [source, id] {
            ArchetypeType next = source->clone_empty();
            next.remove(id);
            return next;
        });
    }

    // A new entity in `archetype`; components default-construct except `uninitialized`.
    [[nodiscard]] Entity spawn(ArchetypeType* archetype, TypeId uninitialized = 0) {
        const Entity entity = entities_.create(Location{.archetype = archetype});
        entities_.location(entity).row = static_cast<uint32_t>(archetype->push(entity, uninitialized));
        return entity;
    }

    // A new entity in `archetype`, copied from `row` of `source`.
    [[nodiscard]] Entity spawn_copy(ArchetypeType* archetype, const ArchetypeType& source, std::size_t row) {
        const Entity entity = entities_.create(Location{.archetype = archetype});
        entities_.location(entity).row = static_cast<uint32_t>(archetype->push_copy(entity, source, row));
        return entity;
    }

    // Moves `entity` to `destination` (see Archetype::migrate) and updates both affected locations.
    void relocate(Entity entity, Location& location, ArchetypeType* destination, TypeId uninitialized = 0) {
        if (location.archetype == destination) {
            return;
        }
        const Entity moved = location.archetype->migrate(location.row, *destination, uninitialized);
        if (moved != entity) {
            entities_.location(moved).row = location.row;
        }
        location.archetype = destination;
        location.row = static_cast<uint32_t>(destination->size() - 1);
    }

    template <class Archetype_, class... Components_, class Self_>
    [[nodiscard]] static std::vector<Archetype_*> matching(Self_& self) {
        const TypeId types[] = {type_id_v<Components_>...};
        std::vector<Archetype_*> archetypes;
        self.archetypes_.supersets(types, archetypes);
        return archetypes;
    }
};

using World = BasicWorld<>;

} // namespace bytee::ecs
