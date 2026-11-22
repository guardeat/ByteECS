#pragma once

// Deferred structural changes: recorded while iterating (each() / queries), applied by flush().
//
//     auto deferred = world.defer();
//     world.each<Entity, const Health>([&](Entity entity, const Health& health) {
//         if (health.points <= 0) {
//             deferred.destroy(entity);
//         }
//     });
//     deferred.flush(); // or world.flush()
//
// flush() applies all detaches, then all attaches, then all destroys, each group in recording order. Changes for
// entities that died in the meantime are skipped (their values destroyed), and so are attaches of a component the
// entity already has (the first one recorded wins).

#include <bytee/ecs/component_info.hpp>
#include <bytee/ecs/detail/payload_arena.hpp>
#include <bytee/ecs/entity.hpp>
#include <bytee/ecs/type_id.hpp>

#include <concepts>
#include <cstddef>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace bytee::ecs {

namespace detail {

// The changes recorded on a world, waiting for flush().
class DeferQueue {
public:
    struct Attach {
        Entity entity;
        const ComponentInfo* info = nullptr;
        std::byte* value = nullptr; // constructed in the arena; null: default-construct at flush()
    };

    struct Detach {
        Entity entity;
        TypeId component = 0;
    };

private:
    std::vector<Detach> detaches_;
    std::vector<Attach> attaches_;
    std::vector<Entity> destroys_;
    PayloadArena values_;

public:
    DeferQueue() = default;
    DeferQueue(const DeferQueue&) = delete;
    DeferQueue& operator=(const DeferQueue&) = delete;
    DeferQueue(DeferQueue&&) noexcept = default;
    DeferQueue& operator=(DeferQueue&& other) noexcept {
        if (this != &other) {
            clear();
            detaches_ = std::move(other.detaches_);
            attaches_ = std::move(other.attaches_);
            destroys_ = std::move(other.destroys_);
            values_ = std::move(other.values_);
        }
        return *this;
    }
    ~DeferQueue() { clear(); }

    template <Component Component_, class... Args_>
    void attach(Entity entity, Args_&&... args) {
        const ComponentInfo& info = component_info_v<Component_>;
        std::byte* value = values_.allocate(info.size, info.alignment);
        std::construct_at(reinterpret_cast<Component_*>(value), std::forward<Args_>(args)...);
        attaches_.push_back(Attach{.entity = entity, .info = &info, .value = value});
    }

    template <Component Component_>
    void attach_default(Entity entity) {
        attaches_.push_back(Attach{.entity = entity, .info = &component_info_v<Component_>, .value = nullptr});
    }

    void detach(Entity entity, TypeId component) { detaches_.push_back(Detach{entity, component}); }
    void destroy(Entity entity) { destroys_.push_back(entity); }

    [[nodiscard]] const std::vector<Detach>& detaches() const noexcept { return detaches_; }
    [[nodiscard]] const std::vector<Attach>& attaches() const noexcept { return attaches_; }
    [[nodiscard]] const std::vector<Entity>& destroys() const noexcept { return destroys_; }
    [[nodiscard]] std::size_t size() const noexcept { return detaches_.size() + attaches_.size() + destroys_.size(); }
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }

    // Drops every recorded change, destroying recorded values that were not consumed.
    void clear() noexcept {
        for (const Attach& attach : attaches_) {
            if (attach.value != nullptr && attach.info->destroy != nullptr) {
                attach.info->destroy(attach.value);
            }
        }
        detaches_.clear();
        attaches_.clear();
        destroys_.clear();
        values_.clear();
    }

    // Marks a recorded value as consumed (moved into the world and destroyed), so clear() does not destroy it again.
    void consume(std::size_t attach_index) noexcept { attaches_[attach_index].value = nullptr; }
};

} // namespace detail

// Records structural changes on a world for its next flush(). Cheap to copy; valid as long as the world.
template <class World_>
class Defer {
private:
    World_* world_ = nullptr;
    detail::DeferQueue* queue_ = nullptr;

public:
    Defer(World_& world, detail::DeferQueue& queue) noexcept
        : world_(&world)
        , queue_(&queue) {}

    // Adds `Component_` constructed from `args` (the value is built now and moved into the world at flush()).
    template <Component Component_, class... Args_>
        requires std::constructible_from<Component_, Args_...> && (!std::same_as<Component_, Entity>)
    void emplace(Entity entity, Args_&&... args) {
        queue_->template attach<Component_>(entity, std::forward<Args_>(args)...);
    }

    template <Component Component_>
        requires(!std::same_as<Component_, Entity>)
    void attach(Entity entity, Component_ value) {
        queue_->template attach<Component_>(entity, std::move(value));
    }

    // Adds a default-constructed `Component_` at flush().
    template <Component Component_>
        requires std::default_initializable<Component_> && (!std::same_as<Component_, Entity>)
    void attach(Entity entity) {
        queue_->template attach_default<Component_>(entity);
    }

    template <Component Component_>
        requires(!std::same_as<Component_, Entity>)
    void detach(Entity entity) {
        queue_->detach(entity, type_id_v<Component_>);
    }

    void destroy(Entity entity) { queue_->destroy(entity); }

    [[nodiscard]] std::size_t size() const noexcept { return queue_->size(); }
    [[nodiscard]] bool empty() const noexcept { return queue_->empty(); }
    // Drops everything recorded so far.
    void clear() noexcept { queue_->clear(); }
    // Applies everything recorded on the world (same as world.flush()).
    void flush() { world_->flush(); }
};

} // namespace bytee::ecs
