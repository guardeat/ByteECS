#pragma once

// Typed view over some columns of one archetype: binds one pointer per column, then reads ptr[row]. A `const T`
// in the type list (or a const archetype) gives read-only access to T. Valid until the archetype changes.

#include <bytee/ecs/config.hpp>

#include <cstddef>
#include <iterator>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace bytee::ecs {

template <class Archetype_, class... Components_>
    requires(sizeof...(Components_) >= 1)
class ArchetypeView {
public:
    static constexpr bool k_readonly_archetype = std::is_const_v<Archetype_>;

    // `T&`, or `const T&` for const T / a const archetype.
    template <class Component_>
    using Reference = std::conditional_t<k_readonly_archetype, const std::remove_const_t<Component_>&, Component_&>;
    template <class Component_>
    using Pointer = std::conditional_t<k_readonly_archetype, const std::remove_const_t<Component_>*, Component_*>;
    using Row = std::tuple<Reference<Components_>...>;

    class iterator {
    public:
        using iterator_concept = std::random_access_iterator_tag;
        using iterator_category = std::random_access_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = std::tuple<std::remove_cvref_t<Components_>...>;
        using reference = Row;
        using pointer = void;

    private:
        const ArchetypeView* view_ = nullptr;
        std::size_t row_ = 0;

    public:
        iterator() noexcept = default;
        iterator(const ArchetypeView& view, std::size_t row) noexcept
            : view_(&view)
            , row_(row) {}

        [[nodiscard]] reference operator*() const { return view_->row(row_); }
        [[nodiscard]] reference operator[](difference_type offset) const { return *(*this + offset); }

        iterator& operator++() noexcept {
            ++row_;
            return *this;
        }
        iterator operator++(int) noexcept {
            iterator previous = *this;
            ++row_;
            return previous;
        }
        iterator& operator--() noexcept {
            --row_;
            return *this;
        }
        iterator operator--(int) noexcept {
            iterator previous = *this;
            --row_;
            return previous;
        }
        iterator& operator+=(difference_type offset) noexcept {
            row_ = static_cast<std::size_t>(static_cast<difference_type>(row_) + offset);
            return *this;
        }
        iterator& operator-=(difference_type offset) noexcept { return *this += -offset; }

        [[nodiscard]] friend iterator operator+(iterator it, difference_type offset) noexcept { return it += offset; }
        [[nodiscard]] friend iterator operator+(difference_type offset, iterator it) noexcept { return it += offset; }
        [[nodiscard]] friend iterator operator-(iterator it, difference_type offset) noexcept { return it -= offset; }
        [[nodiscard]] friend difference_type operator-(const iterator& a, const iterator& b) noexcept {
            return static_cast<difference_type>(a.row_) - static_cast<difference_type>(b.row_);
        }
        [[nodiscard]] friend bool operator==(const iterator& a, const iterator& b) noexcept { return a.row_ == b.row_; }
        [[nodiscard]] friend auto operator<=>(const iterator& a, const iterator& b) noexcept {
            return a.row_ <=> b.row_;
        }
    };

private:
    std::size_t size_ = 0;
    std::tuple<Pointer<Components_>...> columns_;

public:
    explicit ArchetypeView(Archetype_& archetype)
        : size_(archetype.size())
        , columns_{archetype.template column<std::remove_const_t<Components_>>().data()...} {}

    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] Row operator[](std::size_t row) const {
        BYTEE_ECS_ASSERT(row < size_, "ArchetypeView: row {} out of range [0, {})", row, size_);
        return this->row(row);
    }

    // The column of `Component_` (as listed in the view, e.g. `const Velocity`).
    template <class Component_>
    [[nodiscard]] std::span<std::remove_pointer_t<Pointer<Component_>>> get() const noexcept {
        return {std::get<Pointer<Component_>>(columns_), size_};
    }

    [[nodiscard]] iterator begin() const noexcept { return {*this, 0}; }
    [[nodiscard]] iterator end() const noexcept { return {*this, size_}; }

private:
    [[nodiscard]] Row row(std::size_t index) const { return row(index, std::index_sequence_for<Components_...>{}); }

    template <std::size_t... Index_>
    [[nodiscard]] Row row(std::size_t index, std::index_sequence<Index_...>) const {
        return Row{std::get<Index_>(columns_)[index]...};
    }
};

} // namespace bytee::ecs
