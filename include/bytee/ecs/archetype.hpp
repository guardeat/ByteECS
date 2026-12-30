#pragma once

// The components of every entity with one exact signature, structure-of-arrays: one Column per component type (plus
// the Entity column every archetype has), all of equal length. Rows are removed by moving the last row into the gap.

#include <bytee/ecs/archetype_view.hpp>
#include <bytee/ecs/column.hpp>
#include <bytee/ecs/component_info.hpp>
#include <bytee/ecs/config.hpp>
#include <bytee/ecs/entity.hpp>
#include <bytee/ecs/entity_map.hpp>
#include <bytee/ecs/type_id.hpp>

#include <concepts>
#include <cstddef>
#include <flat_map>
#include <memory>
#include <span>
#include <utility>

namespace bytee::ecs {

template <class Allocator_ = std::allocator<std::byte>>
class Archetype {
public:
    using allocator_type = Allocator_;

private:
    using ByteAllocator = typename std::allocator_traits<Allocator_>::template rebind_alloc<std::byte>;

    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
    [[no_unique_address]] Allocator_ allocator_{};
    std::flat_map<TypeId, Column> columns_; // sorted by id: the keys are the signature

public:
    Archetype() { add(component_info_v<Entity>); }
    explicit Archetype(const Allocator_& allocator)
        : allocator_(allocator) {
        add(component_info_v<Entity>);
    }

    Archetype(const Archetype&) = delete;
    Archetype& operator=(const Archetype&) = delete;
    Archetype(Archetype&& other) noexcept
        : size_(std::exchange(other.size_, 0))
        , capacity_(std::exchange(other.capacity_, 0))
        , allocator_(std::move(other.allocator_))
        , columns_(std::move(other.columns_)) {
        other.columns_.clear();
    }
    Archetype& operator=(Archetype&& other) noexcept {
        if (this != &other) {
            destroy_all();
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
            allocator_ = std::move(other.allocator_);
            columns_ = std::move(other.columns_);
            other.columns_.clear();
        }
        return *this;
    }
    ~Archetype() { destroy_all(); }

    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] std::size_t column_count() const noexcept { return columns_.size(); }
    [[nodiscard]] Allocator_ get_allocator() const noexcept { return allocator_; }
    // Sorted type ids, including Entity's.
    [[nodiscard]] std::span<const TypeId> signature() const noexcept { return columns_.keys(); }

    // An empty archetype with the same columns.
    [[nodiscard]] Archetype clone_empty() const { return clone_empty(allocator_); }
    [[nodiscard]] Archetype clone_empty(const Allocator_& allocator) const {
        Archetype clone(allocator);
        for (const auto& [id, column] : columns_) {
            if (id != type_id_v<Entity>) {
                clone.columns_.emplace(id, Column{column.info()});
            }
        }
        return clone;
    }

    void reserve(std::size_t capacity) {
        if (capacity > capacity_) {
            grow_to(capacity);
        }
    }

    // Adds a column; existing rows default-construct the new component.
    void add(const ComponentInfo& info) {
        BYTEE_ECS_ASSERT(!columns_.contains(info.id), "Archetype::add: column {:#x} already present", info.id);
        Column column{info};
        if (capacity_ > 0) {
            ByteAllocator bytes{allocator_};
            column.allocate(bytes, capacity_);
            for (std::size_t row = 0; row < size_; ++row) {
                column.default_construct(row);
            }
        }
        columns_.emplace(info.id, column);
    }

    template <Component Component_>
    void add() {
        add(component_info_v<Component_>);
    }

    // Removes a column (not Entity's), destroying its components.
    void remove(TypeId id) {
        BYTEE_ECS_ASSERT(id != type_id_v<Entity>, "Archetype::remove: the Entity column cannot be removed");
        const auto it = columns_.find(id);
        BYTEE_ECS_ASSERT(it != columns_.end(), "Archetype::remove: no column {:#x}", id);
        ByteAllocator bytes{allocator_};
        it->second.destroy_range(size_);
        it->second.deallocate(bytes);
        columns_.erase(it);
    }

    template <Component Component_>
    void remove() {
        remove(type_id_v<Component_>);
    }

    [[nodiscard]] bool contains(TypeId id) const noexcept { return columns_.contains(id); }

    template <class Component_>
    [[nodiscard]] bool contains() const noexcept {
        return contains(type_id_v<Component_>);
    }

    template <Component Component_>
    [[nodiscard]] std::span<Component_> column() {
        return {reinterpret_cast<Component_*>(raw_column(type_id_v<Component_>).data()), size_};
    }

    template <Component Component_>
    [[nodiscard]] std::span<const Component_> column() const {
        return {reinterpret_cast<const Component_*>(raw_column(type_id_v<Component_>).data()), size_};
    }

    [[nodiscard]] std::span<const Entity> entities() const { return column<Entity>(); }

    [[nodiscard]] Column& raw_column(TypeId id) {
        const auto it = columns_.find(id);
        BYTEE_ECS_ASSERT(it != columns_.end(), "Archetype: no column {:#x}", id);
        return it->second;
    }

    [[nodiscard]] const Column& raw_column(TypeId id) const {
        const auto it = columns_.find(id);
        BYTEE_ECS_ASSERT(it != columns_.end(), "Archetype: no column {:#x}", id);
        return it->second;
    }

    template <Component Component_>
    [[nodiscard]] Component_& at(std::size_t row) {
        BYTEE_ECS_ASSERT(row < size_, "Archetype::at: row {} out of range [0, {})", row, size_);
        return column<Component_>()[row];
    }

    template <Component Component_>
    [[nodiscard]] const Component_& at(std::size_t row) const {
        BYTEE_ECS_ASSERT(row < size_, "Archetype::at: row {} out of range [0, {})", row, size_);
        return column<Component_>()[row];
    }

    template <class... Components_>
    [[nodiscard]] ArchetypeView<Archetype, Components_...> view() {
        return ArchetypeView<Archetype, Components_...>{*this};
    }

    template <class... Components_>
    [[nodiscard]] ArchetypeView<const Archetype, Components_...> view() const {
        return ArchetypeView<const Archetype, Components_...>{*this};
    }

    // Appends a row for `entity`: the other components are default-constructed, except `uninitialized` (whose slot
    // the caller constructs right away). Returns the row.
    std::size_t push(Entity entity, TypeId uninitialized = 0) {
        if (size_ == capacity_) {
            reserve(next_capacity(size_ + 1));
        }
        for (auto&& [id, column] : columns_) {
            if (id == type_id_v<Entity>) {
                std::construct_at(reinterpret_cast<Entity*>(column.slot(size_)), entity);
            } else if (id != uninitialized) {
                column.default_construct(size_);
            }
        }
        return size_++;
    }

    // Appends a row for `entity` whose components are copies of those in `row` of `source`, which has the same columns
    // (and may be this archetype). Returns the row.
    std::size_t push_copy(Entity entity, const Archetype& source, std::size_t row) {
        BYTEE_ECS_ASSERT(row < source.size_, "Archetype::push_copy: row {} out of range [0, {})", row, source.size_);
        if (size_ == capacity_) {
            reserve(next_capacity(size_ + 1)); // before reading: `source` may be this archetype
        }
        for (auto&& [id, column] : columns_) {
            if (id == type_id_v<Entity>) {
                std::construct_at(reinterpret_cast<Entity*>(column.slot(size_)), entity);
            } else {
                column.copy_construct(size_, source.raw_column(id), row);
            }
        }
        return size_++;
    }

    // Lets the components in `row` that hold entities point to the copies.
    void remap_entities(std::size_t row, const EntityMap& copies) {
        for (auto&& [id, column] : columns_) {
            if (column.info().remap_entities != nullptr) {
                column.info().remap_entities(column.slot(row), copies);
            }
        }
    }

    // The first component type that cannot be copied; null if all can.
    [[nodiscard]] const ComponentInfo* find_uncopyable() const noexcept {
        for (const auto& [id, column] : columns_) {
            if (!column.info().is_copyable()) {
                return &column.info();
            }
        }
        return nullptr;
    }

    // Removes `row` by moving the last row into it. Returns the entity that was last (now at `row`, or the removed
    // one if it was last).
    Entity swap_remove(std::size_t row) {
        BYTEE_ECS_ASSERT(row < size_, "Archetype::swap_remove: row {} out of range [0, {})", row, size_);
        const Entity last = column<Entity>()[size_ - 1];
        for (auto&& [id, column] : columns_) {
            column.swap_remove(row, size_);
        }
        --size_;
        return last;
    }

    // Moves `row` to a new row of `destination` (shared columns move, new ones default-construct except
    // `uninitialized`), then removes it here like swap_remove(). Returns swap_remove()'s entity.
    template <class OtherAllocator_>
    Entity migrate(std::size_t row, Archetype<OtherAllocator_>& destination, TypeId uninitialized = 0) {
        BYTEE_ECS_ASSERT(static_cast<const void*>(this) != static_cast<const void*>(&destination),
                         "Archetype::migrate: source and destination are the same");
        BYTEE_ECS_ASSERT(row < size_, "Archetype::migrate: row {} out of range [0, {})", row, size_);
        destination.reserve(destination.next_capacity(destination.size_ + 1));
        for (auto&& [id, column] : destination.columns_) {
            if (id == uninitialized) {
                continue;
            }
            if (const auto source = columns_.find(id); source != columns_.end()) {
                column.move_construct(destination.size_, source->second, row);
            } else {
                column.default_construct(destination.size_);
            }
        }
        ++destination.size_;
        return swap_remove(row);
    }

private:
    template <class>
    friend class Archetype;

    [[nodiscard]] std::size_t next_capacity(std::size_t needed) const noexcept {
        std::size_t capacity = capacity_ == 0 ? 8 : capacity_;
        while (capacity < needed) {
            capacity *= 2;
        }
        return capacity;
    }

    void grow_to(std::size_t capacity) {
        ByteAllocator bytes{allocator_};
        for (auto&& [id, column] : columns_) {
            Column grown{column.info()};
            grown.allocate(bytes, capacity);
            grown.relocate_from(column, size_);
            column.deallocate(bytes);
            column = grown;
        }
        capacity_ = capacity;
    }

    void destroy_all() noexcept {
        ByteAllocator bytes{allocator_};
        for (auto&& [id, column] : columns_) {
            column.destroy_range(size_);
            column.deallocate(bytes);
        }
        columns_.clear();
        size_ = 0;
        capacity_ = 0;
    }
};

// An empty archetype with columns for `Components_` (and Entity).
template <Component... Components_, class Allocator_ = std::allocator<std::byte>>
    requires(!(std::same_as<Components_, Entity> || ...))
[[nodiscard]] Archetype<Allocator_> make_archetype(const Allocator_& allocator = Allocator_{}) {
    Archetype<Allocator_> archetype{allocator};
    (archetype.template add<Components_>(), ...);
    return archetype;
}

} // namespace bytee::ecs
