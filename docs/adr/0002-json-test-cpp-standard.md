# ADR 0002: Hand-written JSON, hand-written test harness, C++23 standard

- **Status:** Accepted
- **Date:** 2026-11-28

## Context

[02-architecture.md](../02-architecture.md#planned-dependencies) left open the choice between nlohmann/json and glaze, and used Catch2 for tests. Starting M1 required settling three things:

1. The JSON library.
2. The unit test framework.
3. The C++ standard: AGENTS.md requires returning errors via `std::expected`, but `std::expected` is part of **C++23**, not C++20.

The app's JSON needs are very narrow: read a few fields from the usage response, the credential file and individual JSONL lines; write `config.json`, `state.json` and the `--status --json` output (a few KB). No reflection, no high speed, no schema needed.

## Options

| Option | Pros | Cons |
|--------|------|------|
| nlohmann/json | Popular, easy API | Very large header, slow to compile; pulls lots of templates into the binary |
| glaze | Fast, reflection | Needs full C++23, template-heavy; its strength (high-speed struct ↔ JSON mapping) is not needed here |
| **Minimal hand-written JSON DOM (`aum::json`)** | No dependency, a few hundred lines, binary size under control; build needs no network | The parser must be tested thoroughly (escapes, unicode, numbers) |

For tests: Catch2 via vcpkg needs a network download at configure time and adds build time; current test needs are only `CHECK` / `REQUIRE` on pure parse functions.

## Decision

- **JSON:** hand-written `Win/src/core/util/json.{h,cpp}`: type `json::Value` (null, bool, number, string, array, object preserving key order), `json::parse()` returning `std::expected<Value, Error>`, `json::dump()`. Full support for `\uXXXX` escapes (including surrogate pairs). Every parse failure returns an error; no exceptions are thrown.
- **Test:** minimal harness `Win/tests/test.h` (`TEST_CASE`, `CHECK`, `REQUIRE`), run via `ctest`.
- **C++ standard:** **C++23** (`CMAKE_CXX_STANDARD 23`), mainly for `std::expected`. MSVC 19.4x and Apple Clang 16+ both have it. The rest of the code is still written in C++20 style and does not depend on any other C++23 feature unless needed.
- There are currently **no third-party dependencies**. `vcpkg.json` (empty manifest) is kept so dependencies can be added later following the convention.

## Consequences

- Builds work offline, and configure is fast.
- The JSON parser must have tests (escapes, negative/exponent numbers, deep nesting, malformed input).
- If JSON needs grow later (e.g. mapping many complex structs), reconsider nlohmann/json in a new ADR, with binary size measurements.
