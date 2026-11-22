#pragma once

#include <bytee/ecs/config.hpp>
#include <bytee/ecs/entity.hpp>
#include <bytee/ecs/type_id.hpp>

#include <concepts>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

namespace bytee::ecs {

/// @brief Many of the same structural op, now. Holds a Pool&; does not own storage.
template <typename Pool_>
class Bulk {
public:
    using pool_type = Pool_;
    using size_type = std::size_t;
    using archetype_type = typename Pool_::ArchetypeType;

private:
    Pool_& pool_;

public:
    explicit Bulk(Pool_& pool)
        : pool_(pool) {}

    [[nodiscard]] std::vector<Entity> create(size_type n) {
        const TypeId ids[] = {bytee::ecs::type_id_v<Entity>};
        archetype_type* dst = pool_.find_or_create(ids, [&] { return archetype_type(pool_.get_allocator()); });
        return spawn_n(dst, n);
    }

    template <typename... Types_>
    [[nodiscard]] std::vector<Entity> create(size_type n) {
        static_assert(sizeof...(Types_) >= 1, "create: use create() for an empty entity");
        static_assert((!std::same_as<Types_, Entity> && ...), "create: entity id is already a column");
        const TypeId ids[] = {bytee::ecs::type_id_v<Entity>, bytee::ecs::type_id_v<Types_>...};
        archetype_type* dst =
            pool_.find_or_create(ids, [&] { return make_archetype<Types_...>(pool_.get_allocator()); });
        return spawn_n(dst, n);
    }

    template <typename Type_>
    void attach(std::span<const Entity> ids) {
        do_attach<Type_>(ids, nullptr);
    }

    template <typename Type_>
    void attach(std::span<const Entity> ids, Type_ value) {
        do_attach<Type_>(ids, &value);
    }

    template <typename Type_, typename... Args_>
    void emplace(std::span<const Entity> ids, Args_&&... args) {
        static_assert(!std::same_as<Type_, Entity>, "bulk: cannot emplace entity id");
        Type_ value(std::forward<Args_>(args)...);
        attach<Type_>(ids, std::move(value));
    }

    template <typename Type_, typename Fn_>
    void emplace_with(std::span<const Entity> ids, Fn_&& fn) {
        static_assert(!std::same_as<Type_, Entity>, "bulk: cannot emplace entity id");

        for (auto& [src, group] : group_by_source(ids)) {
            if (src->template contains<Type_>()) {
                BYTEE_ECS_ASSERT(false, "emplace_with: component already present");
                continue;
            }

            archetype_type* dst = pool_.with_component(src, component_info_v<Type_>);
            dst->reserve(dst->size() + group.size());
            for (Entity id : group) {
                pool_.relocate(id, pool_.location(id), dst, bytee::ecs::type_id_v<Type_>);
                auto& loc = pool_.location(id);
                Type_* slot =
                    reinterpret_cast<Type_*>(loc.archetype->raw_column(bytee::ecs::type_id_v<Type_>).slot(loc.row));
                if constexpr (std::is_invocable_v<Fn_, Entity>) {
                    std::construct_at(slot, fn(id));
                } else {
                    std::construct_at(slot, fn());
                }
            }
        }
    }

    template <typename Type_>
    void detach(std::span<const Entity> ids) {
        static_assert(!std::same_as<Type_, Entity>, "bulk: cannot detach entity id");

        for (auto& [src, group] : group_by_source(ids)) {
            if (!src->template contains<Type_>()) {
                BYTEE_ECS_ASSERT(false, "detach: missing component");
                continue;
            }

            archetype_type* dst = pool_.without_component(src, type_id_v<Type_>);
            dst->reserve(dst->size() + group.size());
            for (Entity id : group) {
                pool_.relocate(id, pool_.location(id), dst);
            }
        }
    }

    void destroy(std::span<const Entity> ids) {
        for (Entity id : ids) {
            pool_.destroy(id);
        }
    }

private:
    [[nodiscard]] std::vector<Entity> spawn_n(archetype_type* dst, size_type n) {
        pool_.reserve(pool_.size() + n);
        dst->reserve(dst->size() + n);
        std::vector<Entity> out;
        out.reserve(n);
        for (size_type i = 0; i < n; ++i) {
            out.push_back(pool_.spawn(dst));
        }
        return out;
    }

    [[nodiscard]] std::unordered_map<archetype_type*, std::vector<Entity>>
    group_by_source(std::span<const Entity> ids) {
        std::unordered_map<archetype_type*, std::vector<Entity>> groups;
        for (Entity id : ids) {
            if (!pool_.contains(id)) {
                BYTEE_ECS_ASSERT(false, "bulk: invalid entity");
                continue;
            }
            groups[pool_.location(id).archetype].push_back(id);
        }
        return groups;
    }

    template <typename Type_>
    void do_attach(std::span<const Entity> ids, const Type_* value) {
        static_assert(!std::same_as<Type_, Entity>, "bulk: cannot attach entity id");

        for (auto& [src, group] : group_by_source(ids)) {
            if (src->template contains<Type_>()) {
                BYTEE_ECS_ASSERT(false, "attach: component already present");
                continue;
            }

            archetype_type* dst = pool_.with_component(src, component_info_v<Type_>);
            dst->reserve(dst->size() + group.size());
            for (Entity id : group) {
                if (value != nullptr) {
                    pool_.relocate(id, pool_.location(id), dst, bytee::ecs::type_id_v<Type_>);
                    auto& loc = pool_.location(id);
                    Type_* slot =
                        reinterpret_cast<Type_*>(loc.archetype->raw_column(bytee::ecs::type_id_v<Type_>).slot(loc.row));
                    std::construct_at(slot, *value);
                } else {
                    pool_.relocate(id, pool_.location(id), dst);
                }
            }
        }
    }
};

} // namespace bytee::ecs
