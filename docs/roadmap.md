# ByteECS — Roadmap

One step per prompt. Each step: plan → implement → from-scratch build of every preset, tests, benchmarks build
(zero noise) → one commit. The goal: the original ByteECS restyled to ByteEngine conventions (namespace
`bytee::ecs`), with generational entities, a real build, tests and benchmarks.

- [x] **Step 0 — Rules & design.** `CLAUDE.md`, `docs/architecture.md`, `docs/roadmap.md`. Decisions: names
  `World` / `Query` / `Entity` (`Defer` keeps its original name); standalone header-only; C++23 (keeps
  `std::flat_map`).
- [x] **Step 1 — Build system.** CMake (INTERFACE target `bytee::ecs`), presets (debug / release / asan / tsan),
  warnings as errors, LTO, sanitizers, `.clang-format` + `format` / `format_check`, doctest harness, the original
  sources moved to `include/bytee/ecs/` and compiling cleanly.
- [x] **Step 2 — Foundations.** `config.hpp` (`BYTEE_ECS_ASSERT` with formatted messages, `BYTEE_ECS_ASSERTS`),
  `type_id.hpp`, `detail/fnv1a.hpp`. Tests.
- [x] **Step 3 — Containers.** `Entity` (index + generation), `detail::EntitySlots` (generational, replaces
  `sparse_vector`) and `detail::SignatureIndex` (was `inverted_map`), no exceptions; the pool uses them (stale
  handles are detected). Tests.
- [x] **Step 4 — Storage.** `ComponentInfo`, `Column`, `Archetype`, `ArchetypeView`. Lifetime-counting tests
  (non-trivial, over-aligned, move-only components).
- [x] **Step 5 — World.** `Pool` becomes `World`; create / destroy / attach / emplace / detach / get / try_get / has;
  internals private. Tests.
- [x] **Step 6 — Queries.** `Query` with `with` / `without`, `each`, range-for, const access. Tests.
- [x] **Step 7 — Bulk & defer.** Tests including deferred changes on entities destroyed before `flush`.
- [x] **Step 8 — Benchmarks & docs.** Published benchmarks (create / attach / detach / destroy / iterate), compared
  with the original; README rewritten for the new API.
- [x] **Step 9 — Copying.** `bulk().copy()` between worlds or within one, `EntityMap`, `find_uncopyable()`; for
  ByteRuntime's prefabs.
- [x] **Step 10 — Several threads.** `parallel_each()` through any object with a `parallel_for`; for ByteRuntime's
  job pool.

## Later
- Archetype transition edge cache (measure first)
- Chunked archetype storage (fixed-size blocks) for better allocation behaviour with many archetypes
- Parallel `each` over archetypes / row ranges
- Packaging: `install()` + `find_package(ByteECS)`, like ByteRender step 19
