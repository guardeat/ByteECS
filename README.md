# ByteECS

A fast, header-only, archetype-based **Entity Component System** in C++23 — part of the ByteEngine family next to
[ByteRender](https://github.com/guardeat/ByteRender) (same conventions, namespace `bytee::`). Standalone: no
dependencies, no renderer required.

```cpp
#include <bytee/ecs/ecs.hpp>

struct Position { float x = 0, y = 0; };
struct Velocity { float x = 0, y = 0; };
struct Health { explicit Health(int p) : points(p) {} int points; };

bytee::ecs::World world;
const bytee::ecs::Entity player = world.create<Position, Velocity>();
world.emplace<Health>(player, 100);          // types without a default constructor need a value
world.get<Velocity>(player) = {1.0f, 0.0f};

world.each<Position, const Velocity>([](Position& p, const Velocity& v) {   // const T: read-only
    p.x += v.x;
    p.y += v.y;
});

for (auto [entity, health] : world.query<bytee::ecs::Entity, Health>().without<Velocity>()) {
    health.points += 1;                      // entities with Health but no Velocity
}

auto deferred = world.defer();               // structural changes while iterating
world.each<bytee::ecs::Entity, const Health>([&](bytee::ecs::Entity e, const Health& h) {
    if (h.points <= 0) deferred.destroy(e);
});
deferred.flush();                            // or world.flush()

auto bulk = world.bulk();                    // many entities at once
const std::vector<bytee::ecs::Entity> bullets = bulk.create<Position, Velocity>(1000);

world.destroy(player);
bool alive = world.contains(player);         // false — and stays false even when the index is reused
```

## Features
- **Archetype storage, structure-of-arrays**: every component type of an archetype is one contiguous column;
  `each` binds one pointer per column and loops.
- **Generational entities**: `Entity` is an index plus a generation (8 bytes). A destroyed entity's handle never
  refers to a later entity that reuses the slot; `try_get` returns null for it, accessors assert in Debug.
- **Queries** across all matching archetypes, with `with<...>()` / `without<...>()` filters, `each` and range-for;
  `const T` for read-only access.
- **Defer** (`defer()` + `flush()`) for safe structural changes while iterating; recorded values live in stable,
  aligned storage until applied.
- **Bulk** create / attach / emplace_with / detach / destroy with one archetype lookup per batch.
- **`parallel_each`** over several threads, with your own job pool: the library starts none.
- **Copy** a group of entities within a world or into another, references between them included.
- **Checks at compile time** where possible (missing default constructors), `BYTEE_ECS_ASSERT` in Debug for the rest
  (destroyed entities, duplicate components, structural changes during `each`). Never throws.
- Custom allocators: `bytee::ecs::BasicWorld<Allocator>` (`World` uses `std::allocator`).

## Performance
1M entities, Apple M5 Pro, Release + LTO (`build/release/bin/bytee_ecs_benchmarks`), compared with the original
ByteECS this library was restyled from:

| Operation | Original | ByteECS | Change |
|---|---|---|---|
| create | 13.95 ns | 12.75 ns | -9% |
| each (3 floats += 3 floats) | 0.43 ns | 0.44 ns | ±0% |
| range-for query | 1.20 ns | 0.72 ns | -40% |
| get (random order) | 10.37 ns | 10.36 ns | ±0% |
| attach | 67.69 ns | 65.06 ns | -4% |
| detach | 39.40 ns | 37.11 ns | -6% |
| bulk attach | 22.02 ns | 21.09 ns | -4% |
| destroy | 56.96 ns | 7.80 ns | -86% |
| bulk create | 4.70 ns | 3.78 ns | -20% |

Per entity, best of 5 runs. The original's `each<Position, const Velocity>` matched no entities at all (its type ids
distinguished `const T` from `T`), so its row was measured with `each<Position, Velocity>`.

## Requirements
- C++23 with `<flat_map>`: Apple Clang 17+, Clang 20+ with libc++, GCC 15+, or an MSVC with `<flat_map>`.
  (Ubuntu 24.04's default GCC 13 / 14 is too old.)
- CMake 3.25+ to build the tests and benchmarks.

## Use
```cmake
include(FetchContent)
FetchContent_Declare(ByteECS
    GIT_REPOSITORY https://github.com/guardeat/ByteECS.git
    GIT_TAG main   # better: pin a commit
)
FetchContent_MakeAvailable(ByteECS)        # or add_subdirectory(ByteECS)
target_link_libraries(my_game PRIVATE bytee::ecs)
```
`BYTEE_ECS_ASSERTS` = `AUTO` (Debug only, default), `ON` or `OFF`.

## Build, test, benchmark
```sh
cmake --preset debug && cmake --build --preset debug && ctest --preset debug      # presets: debug release asan tsan
cmake --preset release && cmake --build --preset release && ./build/release/bin/bytee_ecs_benchmarks
```
Moved the directory? CMake's caches record absolute paths: configure once with `cmake --fresh --preset <preset>` (CMake
older than 3.30: delete `build/`).

## Layout
```
include/bytee/ecs/   world.hpp, entity.hpp, query.hpp, defer.hpp, bulk.hpp, archetype.hpp, column.hpp, ...
include/bytee/ecs/detail/   entity_slots.hpp, signature_index.hpp, payload_arena.hpp, type_name.hpp, fnv1a.hpp
tests/               doctest unit tests and death tests
benchmarks/          micro-benchmarks
docs/                architecture.md, roadmap.md
```

## License
MIT — see [LICENSE](LICENSE).
