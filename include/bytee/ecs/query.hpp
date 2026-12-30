#pragma once

// Every entity that has all of some component types, across all matching archetypes.
//
//     world.query<Position, const Velocity>().each([](Position& p, const Velocity& v) { p.x += v.x; });
//     for (auto [entity, position] : world.query<Entity, Position>().without<Frozen>()) { ... }
//
// with<U...>() / without<U...>() filter archetypes without adding columns. `const T` gives read-only access. A query
// is a snapshot of the matching archetypes: valid until the world changes structurally.

#include <bytee/ecs/archetype_view.hpp>
#include <bytee/ecs/entity.hpp>
#include <bytee/ecs/parallel.hpp>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <tuple>
#include <utility>
#include <vector>

namespace bytee::ecs {

template <class Archetype_, class... Components_>
    requires(sizeof...(Components_) >= 1)
class Query {
public:
    using View = ArchetypeView<Archetype_, Components_...>;
    using Row = typename View::Row;

    // Walks the rows of every matching archetype in turn.
    class iterator {
    public:
        using iterator_concept = std::forward_iterator_tag;
        using iterator_category = std::forward_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = typename View::iterator::value_type;
        using reference = Row;
        using pointer = void;

    private:
        const View* view_ = nullptr;
        const View* views_end_ = nullptr;
        typename View::iterator row_;

    public:
        iterator() noexcept = default;
        iterator(const View* view, const View* views_end, typename View::iterator row) noexcept
            : view_(view)
            , views_end_(views_end)
            , row_(row) {}

        [[nodiscard]] reference operator*() const { return *row_; }

        iterator& operator++() {
            ++row_;
            if (row_ == view_->end()) {
                ++view_;
                if (view_ != views_end_) {
                    row_ = view_->begin();
                }
            }
            return *this;
        }
        iterator operator++(int) {
            iterator previous = *this;
            ++*this;
            return previous;
        }

        [[nodiscard]] friend bool operator==(const iterator& a, const iterator& b) noexcept {
            return a.view_ == b.view_ && (a.view_ == a.views_end_ || a.row_ == b.row_);
        }
    };

private:
    std::vector<Archetype_*> archetypes_; // every match, also empty ones (filters work on these)
    std::vector<View> views_;             // the non-empty ones
    std::size_t size_ = 0;

public:
    explicit Query(std::vector<Archetype_*> archetypes)
        : archetypes_(std::move(archetypes)) {
        rebuild_views();
    }

    // Only archetypes that also have every `Required_` (not added to the rows).
    template <class... Required_>
        requires(sizeof...(Required_) >= 1)
    [[nodiscard]] Query with() && {
        std::erase_if(archetypes_,
                      [](Archetype_* archetype) { return (!archetype->template contains<Required_>() || ...); });
        rebuild_views();
        return std::move(*this);
    }

    template <class... Required_>
        requires(sizeof...(Required_) >= 1)
    [[nodiscard]] Query with() const& {
        return Query{*this}.template with<Required_...>();
    }

    // Only archetypes that have none of `Excluded_`.
    template <class... Excluded_>
        requires(sizeof...(Excluded_) >= 1) && (!(std::same_as<Excluded_, Entity> || ...))
    [[nodiscard]] Query without() && {
        std::erase_if(archetypes_,
                      [](Archetype_* archetype) { return (archetype->template contains<Excluded_>() || ...); });
        rebuild_views();
        return std::move(*this);
    }

    template <class... Excluded_>
        requires(sizeof...(Excluded_) >= 1) && (!(std::same_as<Excluded_, Entity> || ...))
    [[nodiscard]] Query without() const& {
        return Query{*this}.template without<Excluded_...>();
    }

    // Number of matching entities.
    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
    [[nodiscard]] std::size_t archetype_count() const noexcept { return views_.size(); }

    // Calls `function(components...)` per entity: one pointer per column per archetype, then a plain loop (the
    // fastest way to iterate).
    template <class Function_>
        requires std::invocable<Function_&, typename View::template Reference<Components_>...>
    void each(Function_&& function) const {
        for (const View& view : views_) {
            each_row(view, 0, view.size(), function, std::index_sequence_for<Components_...>{});
        }
    }

    // each() on several threads, in ranges of at most `range_size` entities (see ParallelLoops). `function` is called
    // from different threads at the same time, never twice for one entity: it may write the components it is given, and
    // only read anything else.
    template <ParallelLoops Jobs_, class Function_>
        requires std::invocable<Function_&, typename View::template Reference<Components_>...>
    void parallel_each(Jobs_& jobs, std::size_t range_size, Function_&& function) const {
        for (const View& view : views_) {
            jobs.parallel_for(view.size(), range_size, [&view, &function](std::size_t begin, std::size_t end) {
                each_row(view, begin, end, function, std::index_sequence_for<Components_...>{});
            });
        }
    }

    [[nodiscard]] iterator begin() const {
        if (views_.empty()) {
            return {};
        }
        return {views_.data(), views_.data() + views_.size(), views_.front().begin()};
    }

    [[nodiscard]] iterator end() const {
        if (views_.empty()) {
            return {};
        }
        const View* last = views_.data() + views_.size();
        return {last, last, {}};
    }

private:
    void rebuild_views() {
        views_.clear();
        size_ = 0;
        for (Archetype_* archetype : archetypes_) {
            if (!archetype->empty()) {
                views_.emplace_back(*archetype);
                size_ += archetype->size();
            }
        }
    }

    template <class Function_, std::size_t... Index_>
    static void each_row(const View& view, std::size_t begin, std::size_t end, Function_& function,
                         std::index_sequence<Index_...>) {
        const auto columns = std::tuple{view.template get<Components_>().data()...};
        for (std::size_t row = begin; row < end; ++row) {
            function(std::get<Index_>(columns)[row]...);
        }
    }
};

} // namespace bytee::ecs
