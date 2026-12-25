// ByteECS micro-benchmarks: create, iterate, attach, detach, random access and destroy, per entity.
//   bytee_ecs_benchmarks [--quick]   (--quick: 100k entities instead of 1M, for automated runs)
// Build with the release preset for meaningful numbers.

#include <bytee/ecs/ecs.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <random>
#include <string_view>
#include <vector>

namespace ecs = bytee::ecs;

namespace {

struct Position {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Velocity {
    float x = 1.0f;
    float y = 0.5f;
    float z = 0.25f;
};

struct Health {
    int points = 100;
};

// Keeps results observable so the optimizer cannot drop the measured work.
volatile float g_sink = 0.0f;

template <class Function_>
void measure(std::string_view name, std::size_t count, Function_&& function) {
    const auto start = std::chrono::steady_clock::now();
    function();
    const std::chrono::duration<double, std::nano> elapsed = std::chrono::steady_clock::now() - start;
    std::printf("%-34.*s %10.2f ns/entity %10.2f ms\n", static_cast<int>(name.size()), name.data(),
                elapsed.count() / static_cast<double>(count), elapsed.count() / 1e6);
}

} // namespace

int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::string_view{argv[1]} == "--quick";
    const std::size_t count = quick ? 100'000 : 1'000'000;
    std::printf("BECS benchmarks, %zu entities\n", count);

    ecs::World world;
    std::vector<ecs::Entity> entities;
    entities.reserve(count);
    world.reserve(count);

    measure("create<Position, Velocity>", count, [&] {
        for (std::size_t i = 0; i < count; ++i) {
            entities.push_back(world.create<Position, Velocity>());
        }
    });

    measure("each<Position, const Velocity>", count, [&] {
        world.each<Position, const Velocity>([](Position& position, const Velocity& velocity) {
            position.x += velocity.x;
            position.y += velocity.y;
            position.z += velocity.z;
        });
    });

    measure("range-for query<Position>", count, [&] {
        float sum = 0.0f;
        for (auto [position] : world.query<const Position>()) {
            sum += position.x;
        }
        g_sink = sum;
    });

    std::vector<ecs::Entity> shuffled = entities;
    std::shuffle(shuffled.begin(), shuffled.end(), std::mt19937{42});
    measure("get<Position> (random order)", count, [&] {
        float sum = 0.0f;
        for (const ecs::Entity entity : shuffled) {
            sum += world.get<Position>(entity).x;
        }
        g_sink = sum;
    });

    measure("attach<Health>", count, [&] {
        for (const ecs::Entity entity : entities) {
            world.attach<Health>(entity);
        }
    });

    measure("detach<Health>", count, [&] {
        for (const ecs::Entity entity : entities) {
            world.detach<Health>(entity);
        }
    });

    measure("bulk attach<Health>", count, [&] { world.bulk().attach<Health>(entities); });

    measure("destroy", count, [&] {
        for (const ecs::Entity entity : entities) {
            world.destroy(entity);
        }
    });

    measure("bulk create<Position, Velocity>", count,
            [&] { entities = world.bulk().create<Position, Velocity>(count); });
    return world.size() == count ? 0 : 1;
}
