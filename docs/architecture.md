# ByteECS — Architecture

## 1. Goals
- **Fast iteration**: components stored structure-of-arrays per archetype; a query walks contiguous arrays.
- **Fast structural changes**: archetype transitions are cached lookups; bulk operations amortize them; deferred
  changes (`defer()`) are safe during iteration.
- **Safe handles**: an entity handle carries a generation, so a stale handle is detected instead of silently
  addressing a newer entity.
- **Header-only, dependency-free, C++23**, ByteEngine conventions (namespace `bytee::ecs`, `BYTEE_ECS_` macros).

## 2. Layout
```
include/bytee/ecs/
  ecs.hpp              umbrella header
  config.hpp           BYTEE_ECS_ASSERT and build switches
  type_id.hpp          compile-time TypeId (FNV-1a of the type name) and type_name<T>()
  entity.hpp           Entity handle (index + generation)
  parallel.hpp         what parallel_each() asks of a job pool
  entity_map.hpp       original -> copy, for components that hold entities
  component_info.hpp   per-type size, alignment, lifecycle function pointers
  column.hpp           one type-erased component array
  archetype.hpp        the columns of one component signature (SoA)
  archetype_view.hpp   typed iteration over one archetype
  world.hpp            entities, archetypes, attach / detach / get / has
  query.hpp            iteration over every matching archetype, with() / without()
  bulk.hpp             many structural changes at once
  defer.hpp            deferred structural changes (safe during iteration)
  detail/
    entity_slots.hpp   generational entity index -> location, with a free list
    signature_index.hpp signature -> archetype map with an inverted index for superset queries
    fnv1a.hpp          compile-time hashing
tests/                 doctest unit tests (one file per header)
benchmarks/            micro-benchmarks
```

## 3. Entities
- `Entity { uint32_t index; uint32_t generation; }` — 8 bytes, comparable, hashable. `Entity{}` is invalid.
- `detail::EntitySlots` maps an index to `{archetype, row, generation}` — 16 bytes per entity (the generation lives in
  the location's padding, so random lookups cost no more than the original's generation-less 16-byte slots). Destroying an entity bumps the slot's
  generation and pushes the index on a free list; `create()` reuses free indices (LIFO, cache-warm).
- `world.contains(entity)` is true only while the generation matches. Every accessor asserts it in Debug.
- Replaces the original `sparse_vector` (64-slot chunks tracked in a `std::map` of bitsets): the slot array is
  dense and needs no map lookup on the hot path.

## 4. Components and storage
- A component is any `std::destructible`, move-constructible type (concept `Component`). `Entity` itself is an
  implicit column of every archetype.
- `ComponentInfo` (compile-time per type): `TypeId`, size, alignment, and function pointers for copy / move /
  destroy / default-construct — **null when the operation is trivial** (then `memcpy` or nothing).
- `Column`: one aligned, type-erased array (`std::byte*`), allocated through the world's allocator.
- `Archetype`: equal-length columns for one sorted signature, kept in a `std::flat_map<TypeId, Column>`
  (signatures are short; the flat map keeps lookups cache-friendly). Rows are removed by swap-with-last.
- Moving an entity to another archetype (attach / detach) moves the shared columns, default-constructs or
  constructs the new one in place (`emplace`), and destroys the removed one.
- A component type that is not default-constructible can only be added with a value (`attach(e, value)`,
  `emplace<T>(e, args...)`); adding it without a value asserts (the original silently left trivially destructible
  ones uninitialized).

## 5. World
```cpp
bytee::ecs::World world;
const Entity player = world.create<Position, Velocity>();
world.emplace<Health>(player, 100);
world.get<Position>(player).x += 1.0f;
world.detach<Velocity>(player);
world.destroy(player);
```
- Owns archetypes (`detail::SignatureIndex`) and entity slots. Archetype transitions (`+T`, `-T`) are found by
  signature lookup; a transition edge cache is a measured-later optimization.
- Public API: `create`, `destroy`, `contains`, `attach`, `emplace`, `detach`, `get`, `try_get`, `has`, `query`,
  `each`, `bulk`, `defer`, `flush`, `size`, `reserve`. Archetype lookup, spawning and relocation are private (`Bulk`
  is a friend; `flush` applies the deferred changes).
- Movable (archetype addresses are stable across moves: the index owns them), not copyable.

## 6. Queries
```cpp
world.each<Position, const Velocity>([](Position& p, const Velocity& v) { p.x += v.x; });
for (auto [entity, position] : world.query<Entity, Position>().without<Frozen>()) { ... }
```
- `world.query<T...>()` collects the archetypes whose signature contains all `T` (inverted index: intersect the
  posting lists, smallest first). `with<U...>()` / `without<U...>()` filter archetypes without adding columns.
- `each(fn)` binds one pointer per column per archetype, then loops rows — the fastest path. Range-for yields
  tuples of references.
- `const T` in the type list gives read-only access.
- Structural changes during `each` are not allowed (asserted in Debug); use `defer()`.

## 7. Bulk and deferred changes
- `world.bulk()`: create `n` entities, attach / detach / destroy many at once — one archetype lookup per batch.
- `world.parallel_each<...>(jobs, range_size, function)` is `each()` on several threads. The library has none of its own:
  `jobs` is any object with `parallel_for(count, range_size, function(begin, end))` (concept `ParallelLoops`).
- `world.bulk().copy(source, entities)` copies a group of entities from another world, or the same one (prefabs, copying a
  part of a level). Entities held by components are invisible to the library, so a component type that holds some says so
  with `void remap_entities(const EntityMap&)`; it is called on every copy once all exist. References out of the group
  stay as they are in the same world and become the invalid entity in another. `world.find_uncopyable(entity)` names a
  component that cannot be copied, before trying.
- `world.defer()` returns a `Defer` that records destroy / detach / attach / emplace. Values are constructed at once in a payload arena
  (aligned blocks that never move — a growing byte vector would relocate them with `memcpy`, which breaks types that
  point into themselves, and only aligned them to 16 bytes); `flush()` (on the `Defer` or the world) applies every detach, then every attach,
  then every destroy, each group in recording order. Changes for entities destroyed in the meantime, and attaches of
  a component the entity already has, are skipped and their values destroyed.

## 8. Errors, threading
- Never throws (containers included). Programmer errors: `BYTEE_ECS_ASSERT` (Debug by default).
- Not thread-safe for structural changes. Concurrent read-only queries on a world nobody mutates are safe.

## 9. Build and testing
- CMake target `bytee::ecs` (INTERFACE, header-only, C++23). Presets: `debug`, `release`, `asan`, `tsan`.
- Tests: doctest, one test file per header; lifetime tests count constructions / destructions of non-trivial
  components so leaks and double destruction fail tests; ASan+UBSan and TSan presets.
- Benchmarks: create / attach / detach / destroy / iterate at 1M entities, compared before and after changes.
