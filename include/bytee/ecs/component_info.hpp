#pragma once

// What the type-erased storage knows about a component type: id, size, alignment and lifecycle functions. A function
// pointer is null when the operation is trivial: then the storage copies / relocates with memcpy, or does nothing.

#include <bytee/ecs/entity_map.hpp>
#include <bytee/ecs/type_id.hpp>

#include <concepts>
#include <cstddef>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace bytee::ecs {

// Any object type that can be moved into storage and destroyed. Not a reference, not cv-qualified.
template <class Type_>
concept Component = std::is_object_v<Type_> && !std::is_const_v<Type_> && !std::is_volatile_v<Type_> &&
                    !std::is_array_v<Type_> && std::move_constructible<Type_> && std::destructible<Type_>;

// Holds entities that must follow when it is copied together with them (see EntityMap).
template <class Type_>
concept RemapsEntities = requires(Type_& component, const EntityMap& copies) { component.remap_entities(copies); };

struct ComponentInfo {
    TypeId id = 0;
    std::string_view name;
    std::size_t size = 0;
    std::size_t alignment = 0;
    bool trivially_copyable = false;
    bool trivially_default_constructible = false;
    void (*copy_construct)(std::byte* destination, const std::byte* source) = nullptr; // null: memcpy or not copyable
    void (*move_construct)(std::byte* destination, std::byte* source) = nullptr;       // null: relocate with memcpy
    void (*destroy)(std::byte* object) noexcept = nullptr;                             // null: nothing to do
    void (*default_construct)(std::byte* object) = nullptr; // null: nothing to do, or not default-constructible
    void (*remap_entities)(std::byte* object, const EntityMap& copies) = nullptr; // null: holds none

    [[nodiscard]] bool is_copyable() const noexcept { return trivially_copyable || copy_construct != nullptr; }
    [[nodiscard]] bool is_default_constructible() const noexcept {
        return trivially_default_constructible || default_construct != nullptr;
    }
};

namespace detail {

template <Component Type_>
void copy_construct(std::byte* destination, const std::byte* source) {
    std::construct_at(reinterpret_cast<Type_*>(destination), *reinterpret_cast<const Type_*>(source));
}

template <Component Type_>
void move_construct(std::byte* destination, std::byte* source) {
    std::construct_at(reinterpret_cast<Type_*>(destination), std::move(*reinterpret_cast<Type_*>(source)));
}

template <Component Type_>
void destroy(std::byte* object) noexcept {
    std::destroy_at(reinterpret_cast<Type_*>(object));
}

template <Component Type_>
void default_construct(std::byte* object) {
    std::construct_at(reinterpret_cast<Type_*>(object));
}

template <Component Type_>
void remap_entities(std::byte* object, const EntityMap& copies) {
    reinterpret_cast<Type_*>(object)->remap_entities(copies);
}

template <Component Type_>
[[nodiscard]] consteval ComponentInfo make_component_info() noexcept {
    ComponentInfo info{
        .id = type_id_v<Type_>,
        .name = type_name<Type_>(),
        .size = sizeof(Type_),
        .alignment = alignof(Type_),
        .trivially_copyable = std::is_trivially_copyable_v<Type_>,
        .trivially_default_constructible = std::is_trivially_default_constructible_v<Type_>,
    };
    if constexpr (!std::is_trivially_copyable_v<Type_> && std::copy_constructible<Type_>) {
        info.copy_construct = &copy_construct<Type_>;
    }
    // memcpy relocation is valid for trivially copyable types, and for trivially movable + destructible ones.
    if constexpr (!std::is_trivially_copyable_v<Type_> &&
                  !(std::is_trivially_move_constructible_v<Type_> && std::is_trivially_destructible_v<Type_>)) {
        info.move_construct = &move_construct<Type_>;
    }
    if constexpr (!std::is_trivially_destructible_v<Type_>) {
        info.destroy = &destroy<Type_>;
    }
    if constexpr (!std::is_trivially_default_constructible_v<Type_> && std::default_initializable<Type_>) {
        info.default_construct = &default_construct<Type_>;
    }
    if constexpr (RemapsEntities<Type_>) {
        info.remap_entities = &remap_entities<Type_>;
    }
    return info;
}

} // namespace detail

template <Component Type_>
inline constexpr ComponentInfo component_info_v = detail::make_component_info<Type_>();

} // namespace bytee::ecs
