# ColorCore Development Instructions

ColorCore is a CPU-optimized image and video color-grading desktop application designed to run on ordinary laptops without requiring a dedicated GPU.

Before making changes, read:

* `docs/PROJECT_SPEC.md`
* `docs/MILESTONES.md`
* `README.md`

## Primary technologies

* C++20
* Qt 6 Widgets
* OpenCV
* FFmpeg libraries
* CMake
* GoogleTest
* nlohmann/json
* spdlog or a lightweight structured logger
* SSE4.1 and AVX2 with scalar fallback

## Hardware constraints

The application must remain usable on:

* a 4-core laptop CPU,
* 8 GB RAM,
* integrated graphics,
* Windows or Linux.

Do not introduce requirements for:

* CUDA,
* a dedicated GPU,
* Vulkan,
* neural-network models,
* cloud services,
* paid APIs,
* authentication systems,
* web APIs,
* web frontend frameworks.

## General engineering rules

* Work on only one milestone at a time.
* Do not implement future milestones early unless a small foundational abstraction is strictly required.
* Keep the repository compilable after every meaningful change.
* Do not place the entire application in one source file.
* Keep UI, processing, media, threading, memory, scopes, export, and diagnostics code separated.
* Do not put image-processing or FFmpeg logic directly inside Qt widgets.
* Use modern C++20.
* Use RAII for all owned resources.
* Avoid owning raw pointers.
* Prefer `std::unique_ptr` for exclusive ownership.
* Use `std::shared_ptr` only when ownership is genuinely shared.
* Use references, spans, or views for non-owning access.
* Avoid global mutable state.
* Avoid unnecessary singletons.
* Avoid giant classes with unrelated responsibilities.
* Use clear error types and meaningful messages.
* Do not silently ignore failures.
* Do not invent benchmark numbers.
* Do not claim that a feature works unless it has been implemented and verified.
* Add tests alongside important modules.
* Preserve a simple scalar processing path as the correctness reference.
* Measure before optimizing.
* Document important architecture decisions.

## Performance rules

* Do not create worker threads for every frame.
* Use persistent worker threads.
* Do not process video on the UI thread.
* Do not allow unbounded packet, frame, or task queues.
* Do not allocate full-size image buffers repeatedly when they can be reused.
* Do not calculate full-resolution scopes during normal video playback unless explicitly requested.
* Do not process 4K preview frames at full resolution by default.
* Do not use proxy media during final export.
* Do not assume AVX2 or SSE4.1 support.
* Always provide a portable scalar fallback.
* Avoid unnecessary full-frame copies.
* Avoid excessive per-frame logging.
* Keep UI metric updates at a reasonable frequency.

## Threading rules

Use modern C++ concurrency tools where appropriate:

* `std::jthread`
* `std::stop_token`
* `std::mutex`
* `std::condition_variable_any`
* `std::atomic`
* `std::future`

Threading requirements:

* no detached threads,
* no busy waiting,
* clean cancellation,
* deterministic shutdown,
* exception propagation,
* bounded queues,
* no callbacks into destroyed Qt objects,
* no worker access to objects after destruction.

The expected shutdown order is:

1. stop accepting new work,
2. request cancellation,
3. wake blocked workers,
4. join worker threads,
5. clear queues,
6. release processing and media resources,
7. destroy UI-owned state.

## Memory rules

* Use explicit memory budgets for frame pools and caches.
* Reuse large frame buffers.
* Track approximate allocated bytes.
* Bound decoded and processed frame queues.
* Implement safe cache eviction.
* Do not use manual `new` and `delete` unless strongly justified.
* Do not retain original, proxy, decoded, processed, and scope frames indefinitely.
* Use AddressSanitizer during development.

## Processing rules

All important color operations must have a clear scalar reference implementation.

Optimized implementations must be validated against the scalar reference.

For each optimized backend:

* verify numerical correctness,
* document accepted tolerance,
* benchmark using repeatable inputs,
* retain fallback behavior,
* handle image stride correctly,
* handle non-aligned memory,
* handle tail pixels,
* avoid assumptions about contiguous rows unless explicitly guaranteed.

## UI rules

* The UI thread must remain responsive.
* Long operations must expose progress and cancellation.
* Display user-friendly error messages.
* Preserve detailed technical information in logs.
* Image and video previews must preserve aspect ratio.
* Do not stretch media to fill the preview area.
* Continuous slider movement should use reduced preview quality when needed.
* Perform a full-resolution refresh after interaction stops.

## Build rules

The project must use CMake.

Provide options for:

* tests,
* benchmarks,
* AddressSanitizer,
* UndefinedBehaviorSanitizer,
* ThreadSanitizer,
* clang-tidy,
* warnings as errors.

Enable strong compiler warnings for supported compilers.

Do not globally suppress warnings without a documented reason.

## Testing rules

Add unit tests for new algorithms and foundational components.

Add integration tests when a complete workflow becomes available.

Add concurrency tests for:

* queue closure,
* cancellation,
* thread-pool shutdown,
* blocked producers,
* blocked consumers,
* rapid seeking,
* export cancellation.

Add correctness comparisons between:

* scalar and multithreaded output,
* scalar and SSE output,
* scalar and AVX2 output.

Do not weaken tests merely to make them pass.

## Documentation rules

Keep these files updated:

* `README.md`
* `docs/ARCHITECTURE.md`
* `docs/COLOR_PIPELINE.md`
* `docs/THREADING_MODEL.md`
* `docs/MEMORY_MODEL.md`
* `docs/PERFORMANCE_REPORT.md`
* `docs/DEBUGGING_REPORT.md`
* `docs/TEST_STRATEGY.md`

Only document measured performance values.

For real bugs, record:

* symptom,
* root cause,
* debugging method,
* fix,
* regression test.

## Required workflow for every coding task

Before coding:

1. Read this file.
2. Read `docs/PROJECT_SPEC.md`.
3. Read `docs/MILESTONES.md`.
4. Inspect the repository.
5. Identify the active milestone.
6. Check what is already implemented.
7. Avoid replacing working code unnecessarily.

During coding:

1. Implement only the active milestone.
2. Keep changes modular.
3. Add or update tests.
4. Handle errors explicitly.
5. Preserve architecture boundaries.
6. Build frequently.
7. Fix warnings and test failures.
8. Avoid placeholder implementations presented as complete.

After coding:

1. Configure the project.
2. Build the project.
3. Run relevant tests.
4. Run formatting where configured.
5. Run static analysis where configured.
6. Report files created and modified.
7. Report exact commands executed.
8. Report build and test results.
9. Report unresolved limitations.
10. State the next milestone without starting it automatically.

## Current priority

Follow `docs/MILESTONES.md` sequentially.

Do not start video decoding, proxies, export, SIMD, scopes, or advanced grading controls before the preceding milestones and acceptance criteria are complete.
