# ParallelLogLab — Multithreaded C++ WebAssembly Log Analyzer

[![Native CI](https://github.com/prathameshhire/ParallelLogLab/actions/workflows/native-ci.yml/badge.svg)](https://github.com/prathameshhire/ParallelLogLab/actions/workflows/native-ci.yml)
[![WASM CI](https://github.com/prathameshhire/ParallelLogLab/actions/workflows/wasm-ci.yml/badge.svg)](https://github.com/prathameshhire/ParallelLogLab/actions/workflows/wasm-ci.yml)

A C++20 log analytics engine that parses large server logs using a custom thread pool, line-aligned chunking, per-thread aggregation, and a lock-minimized merge phase, with a browser WebAssembly demo.

## Features

- Native CLI.
- Custom thread pool.
- Parallel chunk parser.
- Single-thread vs multithread benchmark.
- WebAssembly browser demo.
- Cloudflare Pages deployment.
- Tests and CI.

## Supported Log Format

ParallelLogLab parses newline-delimited request logs with exactly six whitespace-separated fields:

```text
timestamp ip method path status latency_ms
```

Example:

```text
2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 200 34
```

Rules:

- `timestamp`, `ip`, `method`, and `path` are stored as strings.
- `status` is an integer from `100` through `599`.
- `latency_ms` is a non-negative integer.
- Windows-style trailing `\r` is ignored.
- Malformed lines fail parsing without throwing during normal parser use.
- Empty lines are ignored by range parsing and counted separately.

## Architecture

```text
input log
   |
   v
line-aligned chunker
   |
   +--> worker 1 --> LocalStats
   +--> worker 2 --> LocalStats
   +--> worker 3 --> LocalStats
   +--> worker 4 --> LocalStats
   |
   v
merge/reduce
   |
   v
AnalysisResult JSON/UI
```

The analyzer uses a map-reduce style pipeline. The input file is read into memory once, then split into approximate byte ranges that are adjusted to line boundaries. Each worker parses its own `std::string_view` range, builds a private `LocalStats`, and returns it through a future. The final merge combines counters, maps, and latency vectors into a deterministic `AnalysisResult`.

Line-aligned chunks are needed because arbitrary byte offsets can land inside a log line. If workers started parsing from those offsets, the analyzer could double-count, skip, or corrupt records. Aligning chunk starts to newline boundaries lets every byte belong to one chunk and every complete line be parsed once, including the final line when it has no trailing newline.

Per-thread `LocalStats` avoids lock contention in the hot parse loop. Workers update local maps for endpoints, IPs, statuses, and latencies without taking a shared mutex for every parsed line. The shared work happens after parsing, when the result size is much smaller than the input.

The merge phase is deterministic because status counts are sorted by status code, top endpoints and IPs are sorted by count descending and key ascending for ties, and percentile calculation uses a documented nearest-rank method over a sorted latency copy.

Browser deployment needs COOP/COEP headers because Emscripten pthreads use `SharedArrayBuffer`, which browsers only expose in cross-origin isolated contexts. Cloudflare Pages reads these headers from `web/dist/_headers`.

For a deeper design walkthrough, see [docs/architecture.md](docs/architecture.md).

## Metrics

`AnalysisResult` reports:

- `total_lines_seen`: non-empty lines scanned.
- `valid_lines`: lines that match the supported log format.
- `invalid_lines`: non-empty malformed lines.
- `error_count`: valid lines with `status >= 500`.
- `top_endpoints`: top 5 paths by count, sorted deterministically.
- `top_ips`: top 5 IPs by count, sorted deterministically.
- `status_counts`: status-code distribution sorted by status code.
- `average_latency_ms`: arithmetic mean over valid line latencies.
- `p50_latency_ms`, `p95_latency_ms`, `p99_latency_ms`: nearest-rank percentiles.
- `elapsed_ms`: measured analyzer runtime.
- `throughput_mb_per_sec`: input bytes divided by elapsed runtime in MiB per second.
- `thread_count`: number of chunks/workers represented by the result.

## Native Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Or run the helper script:

```bash
bash scripts/build_native.sh
```

Print CLI usage:

```bash
./build/pll --help
```

## Generate Sample Logs

Generate deterministic synthetic logs:

```bash
./build/pll_log_generator --lines 100000 --output sample-data/sample_100k.log --seed 42
./build/pll_log_generator --lines 100000 --seed 42 > sample-data/sample_100k.log
bash scripts/generate_sample.sh
```

Generated logs under `sample-data/` are ignored by default except for `.gitkeep`.

## Analyze Logs

```bash
./build/pll analyze sample-data/sample_100k.log --threads 4
./build/pll analyze sample-data/sample_100k.log --threads 4 --json
./build/pll analyze sample-data/sample_100k.log --single
./build/pll analyze sample-data/sample_100k.log --compare
```

`--compare` runs a single-threaded baseline and the selected parallel configuration, then prints speedup.

## Benchmark Logs

```bash
./build/pll bench sample-data/sample_100k.log --max-threads 8 --runs 5
./build/pll bench sample-data/sample_100k.log --threads 1,2,4,8 --runs 3 --json
```

Benchmark output reports end-to-end timing, which includes file read and analysis, plus parse-only timing measured inside the analyzer.

Record real benchmark results here after running on a specific machine:

| Machine | Log size | 1 thread | 2 threads | 4 threads | 8 threads | Best speedup |
| --- | --- | --- | --- | --- | --- | --- |
| fill after running benchmarks | fill after running benchmarks | fill after running benchmarks | fill after running benchmarks | fill after running benchmarks | fill after running benchmarks | fill after running benchmarks |

## WebAssembly Build

The browser demo requires Emscripten with pthread support:

```bash
git clone https://github.com/emscripten-core/emsdk.git
cd emsdk
./emsdk install latest
./emsdk activate latest
source ./emsdk_env.sh
```

Then run:

```bash
bash scripts/build_wasm.sh
```

The build copies the static frontend into `web/dist` and emits `parallel_log_lab.js`, `parallel_log_lab.wasm`, and any Emscripten pthread helper files.

## Cloudflare Deployment

Cloudflare Pages can deploy the static browser demo from `web/dist`.

```text
Build command: bash scripts/cloudflare_build.sh
Build output directory: web/dist
```

Pthread-enabled WebAssembly requires COOP/COEP headers. `web/src/_headers` is copied into `web/dist/_headers` during the WASM build. See [docs/deployment.md](docs/deployment.md) for setup, verification, and troubleshooting notes.

## Continuous Integration

Native CI is required and runs the same Release configure, build, and CTest commands used by `scripts/build_native.sh`.

WASM CI is optional. It installs a pinned Emscripten SDK version through `scripts/cloudflare_build.sh`, runs `bash scripts/build_wasm.sh`, and uploads `web/dist` as a build artifact. No Cloudflare secrets are required for normal CI.

## Resume Bullets

Before benchmarks:

- Built ParallelLogLab, a C++20 log analytics engine with a custom thread pool, line-aligned parallel parser, per-thread aggregation, deterministic merge phase, native CLI, benchmark mode, WebAssembly browser demo, Cloudflare Pages deployment, and CI.
- Implemented correctness tests for parser behavior, metrics, JSON escaping, thread pool futures/exceptions, chunk boundaries, and single-thread versus parallel equivalence.

After benchmarks:

- Improved log analysis throughput by Xx on a Y-line / Z MB dataset by replacing single-thread parsing with line-aligned chunking, per-thread `LocalStats`, and a lock-minimized merge phase.
- Shipped a C++20 analytics engine with native CLI and pthread-enabled WebAssembly demo, verified by X unit tests and deployed to Cloudflare Pages with COOP/COEP headers.

## Screenshots And GIF

Place portfolio captures under `docs/screenshots/` after building the browser demo.

Suggested captures:

- `docs/screenshots/browser-demo.png`: generated sample logs analyzed in the WebAssembly UI.
- `docs/screenshots/benchmark-results.png`: CLI benchmark output for a real machine and log size.
- `docs/screenshots/parallel-log-lab-demo.gif`: short walkthrough showing sample generation, analysis, compare, and benchmark.

Capture notes:

- Serve `web/dist` through a local server that sends COOP/COEP headers or deploy to Cloudflare Pages.
- Do not open the demo with `file://`; browser isolation headers will not apply.
- In the browser console, verify `crossOriginIsolated` is `true` before recording the pthread demo.
