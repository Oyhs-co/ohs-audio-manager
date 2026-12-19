# AGENTS.md

## Project state

- Repository is at baseline: no source code, CMake, CI, test suite, formatter config, or lockfile yet. Only `README.md`, `PROJECT_PLAN.md`, and this file exist.
- `PROJECT_PLAN.md` is the design/roadmap authority. It describes intended architecture, not implemented code. Do not assume planned modules exist.
- Next work is `VS-00.1` (minimal CMake/C++23 project) then `VS-00.2` (CI for Windows/MSVC and Linux/GCC). Do not implement audio, MIDI, SQLite, DSP, or lighting in that first change.
- No build/test/lint commands exist yet. Once CMake is added, prefer the repo's presets and `ctest`; report any verification you could not run.

## Language and stack

- Use **C++23** (ISO/IEC 14882:2024), the latest published stable standard. Do not adopt C++26 yet.
- Prefer C++23 features where they remove code or copies: `std::expected` for recoverable errors, `std::span`/`std::string_view` for non-owning views, `std::ranges`/`views`, monadic `std::optional`, `std::flat_map`/`std::flat_set`, `std::print`/`std::format`, `std::mdspan`, `std::generator`, `std::move_only_function`.
- Do not use `import std`/`std.compat` or C++ modules until CI proves MSVC, GCC, and Clang support; use headers. Do not use `std::stacktrace` in the audio callback. Do not ship `-march=native`; keep binaries portable.
- Approved stack: wxWidgets (GUI), miniaudio (audio I/O), RtMidi (MIDI), SQLite (persistence), CMake, GoogleTest, GitHub Actions, clang-format/clang-tidy.
- Use CMake presets + Ninja and `ccache`/`sccache` when the build exists. Keep Debug (sanitizers) and Release (LTO) configurations separate; measure before enabling PGO.
- Do not change the stack or add dependencies without a concrete blocking reason and a license audit. Record new dependencies in `legal/` when it exists.
- Project documentation is written in Spanish; keep that convention. Code identifiers/comments follow normal C++ style.

## Architecture rules

- Modular monolith, not microservices. Layers: Presentation → Application → Domain; Infrastructure and Audio/Hardware adapt to domain contracts.
- Planned layout: `apps/desktop/`, `core/{domain,application,common}/`, `modules/*`, `infrastructure/*`, `tests/*`, `docs/architecture/adr/`, `legal/`.
- Domain must stay independent of wxWidgets, miniaudio, RtMidi, and SQLite. The audio engine must not depend on wxWidgets.
- Do not create empty directories/modules for future phases. Add a module only when its slice needs it.
- MIDI maps to application commands; it must not mutate deck/mixer internals directly. Lighting stays decoupled from the audio engine.

## Hard constraints

- Audio callback: no filesystem, SQLite, network, UI, synchronous logging, blocking locks, or repeated allocations. Prefer preallocated buffers, atomics, and non-blocking command/telemetry queues.
- Never let exceptions escape the audio callback. The UI must not destroy resources the callback may be using.
- Do not put domain logic in wxWidgets windows. Do not store music files in SQLite (references/metadata only).
- Work one vertical slice at a time; do not pull features from later phases. Never claim a test passed if it was not run.
- New non-trivial logic needs a small unit test or assert-based self-check.

## Existing instruction files

- No other instruction files (`CLAUDE.md`, `.cursor/rules/`, `.github/copilot-instructions.md`, `opencode.json`).
- If `PROJECT_PLAN.md` and actual code disagree, trust the code and update the plan.
