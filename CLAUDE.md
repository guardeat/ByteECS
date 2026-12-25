# ByteECS — Project Rules

ByteECS ("Bytee ECS") is a fast, header-only, archetype-based Entity Component System in C++23, part of the ByteEngine
family next to ByteRender (same conventions, namespace `bytee::`). It is standalone: no dependencies, no ByteRender
required. **Performance is a primary goal.**

- Design: `docs/architecture.md`
- Plan: `docs/roadmap.md`

## Workflow
1. One roadmap step at a time. Never implement beyond the current step.
2. Plan the step before coding it; discuss design changes first, update `docs/architecture.md`, then implement.
3. Every step ends with a from-scratch build of **every preset** (`debug`, `release`, `asan`, `tsan`), tests
   passing, benchmarks building, `format_check` clean — then **one commit**. Judge every stage by its **exit code**,
   not only by searching logs for warnings.
4. If a step reveals a problem with an earlier decision, stop and raise it — never silently work around it.

## Zero-noise policy (100% clean)
- Configure, build, link and tests produce **zero warnings** (compiler, linker, CMake, third-party build scripts).
- Running tests and benchmarks produces no output beyond their own results.
- Fix root causes. Suppressing a message is only acceptable when it is provably harmless, and is documented where done.
- Code touching object lifetimes (columns, relocation, deferred payloads) is verified under ASan+UBSan before
  committing; anything claiming thread safety also under TSan.

## Architecture rules (non-negotiable)
1. **Header-only and dependency-free.** Only the C++ standard library. Tests and benchmarks may use pinned
   third-party code (doctest), never the library itself.
2. Layering: `meta` (type ids) ← `container` ← storage (`ComponentInfo`, `Column`, `Archetype`) ← `World`
   ← `Query` / `Bulk` / `Defer` ← user code. Lower layers never include higher ones.
3. **No static classes, no singletons, no global mutable state.** Every object is an instance; compile-time
   constants (type ids, component info) are the only "globals".
4. Entities are generational handles (`Entity`: index + generation). A destroyed entity's handle never refers to a
   later entity.
5. Component storage is structure-of-arrays per archetype; queries iterate contiguous columns.
6. No virtual dispatch. Type erasure only through `ComponentInfo` function pointers (null when trivial).
7. Internal machinery (archetype lookup, relocation, spawning) is not part of the public `World` API.

## Performance rules
- No heap allocation, exceptions, RTTI, virtual calls or locks on hot paths (`get`, `has`, query iteration).
- Trivial component types are moved and copied with `memcpy`; non-trivial ones through `ComponentInfo`.
- Asserts compile out in Release. Release builds use LTO.
- Measure before and after optimizations that complicate code; keep benchmarks in `benchmarks/`.

## Error handling
- The library never throws (also not from its containers).
- Programmer errors: `BYTEE_ECS_ASSERT(condition, "message {}", args...)` — on in Debug, compiled out otherwise
  (`BYTEE_ECS_ASSERTS`: `AUTO` / `ON` / `OFF`).
- No `dynamic_cast` / `typeid`.

## Code style
- Types, classes, enums, concepts: `PascalCase` — `World`, `Entity`, `ComponentInfo`, `SparseSet`
- Functions, variables: `snake_case` — `create()`, `attach()`, `component_info_v`
- **Template parameters: `PascalCase_` (trailing underscore)** — `template <class Component_, class Allocator_>`
- Private members: trailing underscore — `columns_`, `size_`. Public fields of plain structs: plain — `info.size`
- Constants: `k_` prefix — `k_chunk_size`
- Macros: `BYTEE_ECS_` prefix, `UPPER_SNAKE_CASE`
- Namespaces (all lowercase): `bytee::ecs`, internals in `bytee::ecs::detail`. Code inside namespace `std` spells
  names fully qualified: `::bytee::ecs::...`.
- Standard-library interop names keep their standard spelling where the standard requires them (`value_type`,
  `iterator`, `size_type`, `begin()`, `get_allocator()`).
- Files: `snake_case.hpp`, one main type per file, under `include/bytee/ecs/`. CMake modules: `snake_case.cmake`.
- Formatting enforced by `.clang-format` (the ByteRender style: 4 spaces, 120 columns). Warnings are errors.
- Comments: plain `//`, explaining why and contracts; no Doxygen markup.

### Class / struct layout
In this order, omitting empty sections:
```cpp
class Example {
public:   // 1. public types: nested types and `using` aliases used outside the class
private:  // 2. member variables, plus private nested types used only internally
public:   // 3. public functions: constructors, destructor, operators, methods
private:  // 4. private functions, private constructors, friend declarations
};
```
Plain-data structs list their fields first, then any functions.

## Modern C++ (C++23)
- `std::string_view` for non-owning strings; `std::format` for messages; `std::span` instead of pointer + count.
- `enum class` always. `[[nodiscard]]`, `constexpr`, `noexcept` where they apply.
- `std::source_location` instead of `__FILE__` / `__LINE__`.
- No owning raw pointers or naked `new`/`delete` outside allocators and column storage.
- Templates when they are the right fit, **always constrained with concepts**.

## Platforms & toolchain
- C++23 with `<flat_map>`: Apple Clang 17+, Clang 20+ (libc++), GCC 15+, MSVC with a `<flat_map>`-capable STL.
  Ubuntu 24.04's default GCC (13 / 14) is too old.
- Minimum CMake 3.25. Tests: doctest (FetchContent, pinned by version and SHA-256).
