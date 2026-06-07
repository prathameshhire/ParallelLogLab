# AGENTS.md

## Project Purpose

ParallelLogLab is a portfolio-quality C++20 project for end-to-end multithreaded log analytics. It will provide a native CLI, benchmark mode, WebAssembly browser demo using Emscripten pthreads, static web frontend deployable to Cloudflare Pages, tests, docs, CI, and resume-ready README content.

## Expected Repo Layout

```text
.
|-- CMakeLists.txt
|-- AGENTS.md
|-- PLAN.md
|-- README.md
|-- include/
|   `-- parallelloglab/
|-- src/
|-- tests/
|-- cli/
|-- wasm/
|-- web/
|-- scripts/
|-- docs/
`-- .github/
    `-- workflows/
```

Keep source boundaries clear:

- `include/` contains public C++ headers.
- `src/` contains core parser, metrics, aggregation, threading, and analyzer implementation.
- `cli/` contains the native command-line entry point.
- `tests/` contains unit and correctness tests.
- `wasm/` contains the Emscripten bridge and WebAssembly-specific entry points.
- `web/` contains plain static frontend assets.
- `scripts/` contains repeatable build and utility scripts.
- `docs/` contains supporting architecture notes, screenshots, and deployment details.

## Standards And Dependencies

- Use C++20.
- Avoid unnecessary runtime dependencies.
- Prefer standard library C++ unless a dependency is clearly justified.
- Keep the frontend plain HTML, CSS, and JavaScript.
- Do not use CDN dependencies in the frontend.

## Native Build Command

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Debug Build Command

```bash
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j
ctest --test-dir build-debug --output-on-failure
```

## Web Build Command

```bash
bash scripts/build_wasm.sh
```

## Formatting Expectations

- Use clear names.
- Keep functions small.
- Use RAII for resource ownership.
- Do not detach threads.
- Do not use busy waiting.

## Threading Expectations

- Use `std::thread`, `std::mutex`, `std::condition_variable`, `std::future`, or `std::packaged_task` where useful.
- Use `std::atomic` where appropriate.
- Do not protect every parsed log line with a global mutex.
- Use per-thread `LocalStats` and merge results afterward.

## Testing Expectations

- Add or update tests for parser, aggregation, thread pool, and parallel correctness.
- Do not weaken or delete tests to make them pass.

## Done Criteria

- The repo builds natively.
- Tests pass.
- `README.md` explains architecture and how to run.
