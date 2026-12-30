#pragma once

// One type-erased component array of an archetype: aligned storage for `capacity` objects of one component type. The
// archetype tracks how many are alive (its size); the column only constructs, moves and destroys what it is told.

#include <bytee/ecs/component_info.hpp>
#include <bytee/ecs/config.hpp>

#include <cstddef>
#include <cstring>
#include <memory>
#include <utility>

namespace bytee::ecs {

class Column {
private:
    const ComponentInfo* info_ = nullptr;
    std::byte* data_ = nullptr;       // aligned start of the objects
    std::byte* allocation_ = nullptr; // what the allocator returned (data_ is aligned within it)
    std::size_t allocation_bytes_ = 0;

public:
    Column() noexcept = default;
    explicit Column(const ComponentInfo& info) noexcept
        : info_(&info) {}

    [[nodiscard]] const ComponentInfo& info() const noexcept { return *info_; }
    [[nodiscard]] std::byte* data() noexcept { return data_; }
    [[nodiscard]] const std::byte* data() const noexcept { return data_; }

    [[nodiscard]] std::byte* slot(std::size_t index) noexcept { return data_ + index * info_->size; }
    [[nodiscard]] const std::byte* slot(std::size_t index) const noexcept { return data_ + index * info_->size; }

    // Storage for `capacity` objects (none constructed). The column must not hold storage yet.
    template <class ByteAllocator_>
    void allocate(ByteAllocator_& allocator, std::size_t capacity) {
        BYTEE_ECS_ASSERT(allocation_ == nullptr, "Column::allocate: storage already allocated");
        if (capacity == 0) {
            return;
        }
        const std::size_t bytes = capacity * info_->size;
        const std::size_t total = bytes + info_->alignment; // room to align the start
        std::byte* allocation = std::allocator_traits<ByteAllocator_>::allocate(allocator, total);
        void* start = allocation;
        std::size_t space = total;
        data_ = static_cast<std::byte*>(std::align(info_->alignment, bytes, start, space)); // cannot fail: padded
        allocation_ = allocation;
        allocation_bytes_ = total;
    }

    // Releases the storage; objects must already be destroyed.
    template <class ByteAllocator_>
    void deallocate(ByteAllocator_& allocator) noexcept {
        if (allocation_ != nullptr) {
            std::allocator_traits<ByteAllocator_>::deallocate(allocator, allocation_, allocation_bytes_);
        }
        data_ = nullptr;
        allocation_ = nullptr;
        allocation_bytes_ = 0;
    }

    // Default-constructs slot `index`; asserts for component types that are not default-constructible.
    void default_construct(std::size_t index) {
        BYTEE_ECS_ASSERT(info_->is_default_constructible(),
                         "component with type id {:#x} is not default-constructible: add it with a value", info_->id);
        if (info_->default_construct != nullptr) {
            info_->default_construct(slot(index));
        }
    }

    // Move-constructs slot `index` from `source`'s slot `source_index` (the source object stays to be destroyed).
    void move_construct(std::size_t index, Column& source, std::size_t source_index) {
        if (info_->move_construct != nullptr) {
            info_->move_construct(slot(index), source.slot(source_index));
        } else {
            std::memcpy(slot(index), source.slot(source_index), info_->size);
        }
    }

    // Copy-constructs slot `index` from `source`'s slot `source_index`. The component type is copyable (asserted).
    void copy_construct(std::size_t index, const Column& source, std::size_t source_index) {
        BYTEE_ECS_ASSERT(info_->is_copyable(), "component {} cannot be copied", info_->name);
        if (info_->copy_construct != nullptr) {
            info_->copy_construct(slot(index), source.slot(source_index));
        } else {
            std::memcpy(slot(index), source.slot(source_index), info_->size);
        }
    }

    void destroy(std::size_t index) noexcept {
        if (info_->destroy != nullptr) {
            info_->destroy(slot(index));
        }
    }

    void destroy_range(std::size_t count) noexcept {
        if (info_->destroy == nullptr) {
            return;
        }
        for (std::size_t index = 0; index < count; ++index) {
            info_->destroy(slot(index));
        }
    }

    // Moves the first `count` objects of `source` into this (empty) column's storage and destroys them in `source`.
    void relocate_from(Column& source, std::size_t count) {
        if (count == 0) {
            return;
        }
        if (info_->move_construct == nullptr) {
            std::memcpy(data_, source.data_, count * info_->size);
            return;
        }
        for (std::size_t index = 0; index < count; ++index) {
            info_->move_construct(slot(index), source.slot(index));
        }
        source.destroy_range(count);
    }

    // Removes object `index` of `count` by moving the last one into its place.
    void swap_remove(std::size_t index, std::size_t count) {
        BYTEE_ECS_ASSERT(index < count, "Column::swap_remove: index {} out of range [0, {})", index, count);
        destroy(index);
        if (index + 1 < count) {
            move_construct(index, *this, count - 1);
            destroy(count - 1);
        }
    }
};

} // namespace bytee::ecs
