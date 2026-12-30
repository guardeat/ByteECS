// parallel_each: every matching entity once, whatever the split.

#include <bytee/ecs/ecs.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

namespace ecs = bytee::ecs;

namespace {

struct Counter {
    int visits = 0;
    int seen = 0;
};
struct Input {
    int value = 0;
};
struct Tag {};

// A thread per range.
struct ThreadPerRange {
    std::atomic<int> ranges = 0;

    template <class Function_>
    void parallel_for(std::size_t count, std::size_t range_size, Function_&& function) {
        std::vector<std::jthread> threads;
        for (std::size_t begin = 0; begin < count; begin += range_size) {
            ++ranges;
            threads.emplace_back(
                [&function, begin, end = std::min(count, begin + range_size)] { function(begin, end); });
        }
    }
};

} // namespace

TEST_CASE("parallel_each visits every matching entity once, with its own components") {
    ecs::World world;
    for (int i = 0; i < 100; ++i) {
        const ecs::Entity entity = world.create<Counter, Input>();
        world.get<Input>(entity).value = i;
        if (i % 3 == 0) {
            world.attach<Tag>(entity); // another archetype
        }
    }
    static_cast<void>(world.create<Input>()); // does not match
    ThreadPerRange jobs;
    world.parallel_each<Counter, const Input>(jobs, 16, [](Counter& counter, const Input& input) {
        ++counter.visits;
        counter.seen = input.value;
    });
    CHECK(jobs.ranges == 5 + 3); // 66 and 34 entities
    std::size_t visited = 0;
    world.each<const Counter, const Input>([&](const Counter& counter, const Input& input) {
        CHECK(counter.visits == 1);
        CHECK(counter.seen == input.value);
        ++visited;
    });
    CHECK(visited == 100);
    static_cast<void>(world.create<>()); // structural changes are allowed again
}
