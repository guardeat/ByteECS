#pragma once

#include <bytee/ecs/archetype.hpp>
#include <bytee/ecs/bulk.hpp>
#include <bytee/ecs/config.hpp>
#include <bytee/ecs/defer.hpp>
#include <bytee/ecs/detail/entity_slots.hpp>
#include <bytee/ecs/detail/signature_index.hpp>
#include <bytee/ecs/entity.hpp>
#include <bytee/ecs/poolview.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace bytee::ecs {

/// @brief Owns archetypes and entity locations (generational entity slots).
template <typename Alloc_ = std::allocator<std::byte>>
class Pool {
public:
    using allocator_type = Alloc_;
    using size_type = std::size_t;
    using archetype_type = Archetype<Alloc_>;

    struct Location {
        archetype_type* archetype = nullptr;
        size_type row = 0;
    };

private:
    [[no_unique_address]] Alloc_ alloc_{};
    detail::SignatureIndex<archetype_type> archetypes_{};
    detail::EntitySlots<Location> entities_{};
    detail::DeferQueue defer_queue_{};

public:
    Pool() = default;

    explicit Pool(const Alloc_& alloc)
        : alloc_(alloc) {}

    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    Pool(Pool&&) noexcept = default; // archetype addresses (held by entity locations) survive moves
    Pool& operator=(Pool&&) noexcept = default;

    [[nodiscard]] Alloc_ get_allocator() const noexcept { return alloc_; }

    [[nodiscard]] size_type size() const noexcept { return entities_.size(); }

    [[nodiscard]] bool empty() const noexcept { return entities_.empty(); }

    [[nodiscard]] bool contains(Entity id) const noexcept { return entities_.contains(id); }

    void reserve(size_type n) { entities_.reserve(n); }

    [[nodiscard]] Entity create() {
        const TypeId ids[] = {bytee::ecs::type_id_v<Entity>};
        return spawn(ensure(ids, [this] { return archetype_type(alloc_); }));
    }

    template <typename... Types_>
    [[nodiscard]] Entity create() {
        static_assert(sizeof...(Types_) >= 1, "create: use create() for an empty entity");
        static_assert((!std::same_as<Types_, Entity> && ...), "create: entity id is already a column");
        const TypeId ids[] = {bytee::ecs::type_id_v<Entity>, bytee::ecs::type_id_v<Types_>...};
        return spawn(ensure(ids, [this] { return archetype_type::template of<Types_...>(alloc_); }));
    }

    void destroy(Entity id) {
        Location& loc = location(id);
        const size_type old_row = loc.row;
        const Entity last = loc.archetype->swap_remove_row(old_row);
        if (last != id) {
            entities_.location(last).row = old_row;
        }
        entities_.destroy(id);
    }

    [[nodiscard]] archetype_type* transition_add(archetype_type* src, const ComponentInfo& info) {
        auto keys = src->signature();
        std::vector<TypeId> sig(keys.begin(), keys.end());
        sig.push_back(info.id);
        return ensure(sig, [src, &info] {
            archetype_type next = src->clone_empty();
            next.add(info);
            return next;
        });
    }

    template <typename Type_>
    [[nodiscard]] archetype_type* transition_add(archetype_type* src) {
        return transition_add(src, component_info_v<Type_>);
    }

    [[nodiscard]] archetype_type* transition_remove(archetype_type* src, TypeId id) {
        auto keys = src->signature();
        std::vector<TypeId> sig(keys.begin(), keys.end());
        std::erase(sig, id);
        return ensure(sig, [src, id] {
            archetype_type next = src->clone_empty();
            next.remove(id);
            return next;
        });
    }

    template <typename Type_>
    [[nodiscard]] archetype_type* transition_remove(archetype_type* src) {
        return transition_remove(src, bytee::ecs::type_id_v<Type_>);
    }

    template <typename Type_>
    void attach(Entity id) {
        static_assert(!std::same_as<Type_, Entity>, "attach: entity id is already a column");
        Location& loc = location(id);
        if (loc.archetype->template contains<Type_>()) {
            BYTEE_ECS_ASSERT(false, "attach: component already present");
            return;
        }
        archetype_type* dst = transition_add<Type_>(loc.archetype);
        relocate(id, loc, dst);
    }

    template <typename Type_, typename... Args_>
    Type_& emplace(Entity id, Args_&&... args) {
        static_assert(!std::same_as<Type_, Entity>, "emplace: entity id is already a column");
        Location& loc = location(id);
        if (loc.archetype->template contains<Type_>()) {
            BYTEE_ECS_ASSERT(false, "emplace: component already present");
            return get<Type_>(id);
        }
        archetype_type* dst = transition_add<Type_>(loc.archetype);
        relocate(id, loc, dst, bytee::ecs::type_id_v<Type_>);
        Type_* ptr = reinterpret_cast<Type_*>(loc.archetype->raw_column(bytee::ecs::type_id_v<Type_>).slot(loc.row));
        std::construct_at(ptr, std::forward<Args_>(args)...);
        return *ptr;
    }

    template <typename Type_>
    Type_& attach(Entity id, Type_ value) {
        return emplace<Type_>(id, std::move(value));
    }

    template <typename Type_>
    void detach(Entity id) {
        static_assert(!std::same_as<Type_, Entity>, "detach: cannot remove entity id");
        Location& loc = location(id);
        if (!loc.archetype->template contains<Type_>()) {
            BYTEE_ECS_ASSERT(false, "detach: missing component");
            return;
        }
        archetype_type* dst = transition_remove<Type_>(loc.archetype);
        relocate(id, loc, dst);
    }

    template <typename Type_>
    [[nodiscard]] Type_& get(Entity id) {
        Location& loc = location(id);
        return loc.archetype->template at<Type_>(loc.row);
    }

    template <typename Type_>
    [[nodiscard]] const Type_& get(Entity id) const {
        const Location& loc = location(id);
        return loc.archetype->template at<Type_>(loc.row);
    }

    template <typename Type_>
    [[nodiscard]] bool has(Entity id) const {
        return location(id).archetype->template contains<Type_>();
    }

    template <typename... Types_>
    [[nodiscard]] PoolView<archetype_type, Types_...> view() {
        std::vector<archetype_type*> matches;
        archetypes_.supersets(query<Types_...>(), matches);
        return make_view<archetype_type, Types_...>(std::move(matches));
    }

    template <typename... Types_>
    [[nodiscard]] PoolView<const archetype_type, Types_...> view() const {
        std::vector<const archetype_type*> matches;
        archetypes_.supersets(query<Types_...>(), matches);
        return make_view<const archetype_type, Types_...>(std::move(matches));
    }

    template <typename... Types_, typename Fn_>
    void each(Fn_&& fn) {
        view<Types_...>().each(std::forward<Fn_>(fn));
    }

    template <typename... Types_, typename Fn_>
    void each(Fn_&& fn) const {
        view<Types_...>().each(std::forward<Fn_>(fn));
    }

    [[nodiscard]] Bulk<Pool> bulk() { return Bulk<Pool>{*this}; }

    [[nodiscard]] Defer<Pool> defer() { return Defer<Pool>{*this, &defer_queue_}; }

    void flush() { defer().flush(); }

    [[nodiscard]] Location& location(Entity id) { return entities_.location(id); }

    [[nodiscard]] const Location& location(Entity id) const { return entities_.location(id); }

    template <typename Fn_>
    [[nodiscard]] archetype_type* ensure(std::span<const TypeId> sig, Fn_&& fn) {
        if (archetype_type* existing = archetypes_.find(sig)) {
            return existing;
        }
        return &archetypes_.insert(sig, std::forward<Fn_>(fn)());
    }

    [[nodiscard]] Entity spawn(archetype_type* archetype) {
        const Entity id = entities_.create(Location{archetype, 0});
        entities_.location(id).row = archetype->push(id);
        return id;
    }

    void relocate(Entity id, Location& loc, archetype_type* dst, TypeId skip_column = {}) {
        if (loc.archetype == dst) {
            return;
        }
        const size_type old_row = loc.row;
        const Entity last = loc.archetype->migrate_row(old_row, *dst, skip_column);
        if (last != id) {
            entities_.location(last).row = old_row;
        }
        loc.archetype = dst;
        loc.row = dst->size() - 1;
    }

private:
    template <typename... Types_>
    [[nodiscard]] static std::span<const TypeId> query() {
        static const TypeId ids[] = {bytee::ecs::type_id_v<Types_>...};
        return ids;
    }

    template <typename Archetype_, typename... Types_>
    [[nodiscard]] static PoolView<Archetype_, Types_...> make_view(std::vector<Archetype_*> archetypes) {
        return PoolView<Archetype_, Types_...>{archetypes};
    }
};

} // namespace bytee::ecs
