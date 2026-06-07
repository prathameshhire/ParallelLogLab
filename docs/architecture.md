# Architecture

ParallelLogLab is organized around a small C++20 core that can run in two environments: a native CLI and an Emscripten WebAssembly module. The central design goal is to parse large logs without adding a shared lock to every parsed line.

## Parser

The parser accepts one request log per line:

```text
timestamp ip method path status latency_ms
```

`parse_line` works on `std::string_view` so it can inspect input without copying the full buffer. A successful parse stores owned strings in `LogEntry` for fields that need to survive after the input view is advanced. Malformed input returns `false` instead of throwing, which keeps normal bad-log handling cheap and predictable.

The analyzer uses `parse_line_view`, a view-based parser path that returns field views plus parsed numeric values. That lets the hot analytics loop avoid constructing a full `LogEntry` and allocating unused `timestamp` and `method` strings for every valid line. The returned views point into the original input line and are consumed immediately; only map keys that must outlive the line are copied into owned `std::string` storage.

Validation is intentionally narrow:

- `timestamp`, `ip`, `method`, and `path` must be present.
- `status` must be numeric and in the range `100` through `599`.
- `latency_ms` must be numeric and non-negative.
- A trailing `\r` is ignored so CRLF input works.

`parse_range` scans a byte range inside a larger `std::string_view`. It ignores empty lines, counts malformed non-empty lines, and handles a final line without a trailing newline.

## ThreadPool

The custom `ThreadPool` owns a fixed set of `std::thread` workers. Tasks are stored in a queue protected by `std::mutex` and signaled with `std::condition_variable`, so idle workers block instead of busy waiting.

Submitted work is wrapped in `std::packaged_task`, which gives callers a `std::future<T>`. Return values flow through the future, and exceptions thrown inside tasks are captured by the packaged task and rethrown when the caller calls `future.get()`.

Shutdown is explicit and also happens from the destructor. The shutdown path is idempotent, rejects new submissions, wakes all workers, drains accepted work, and joins every thread. Threads are never detached.

## Chunking

Parallel parsing starts by splitting the input into approximate byte ranges. Raw byte offsets are not enough because a split can land in the middle of a log line. `compute_line_aligned_chunks` adjusts chunk starts to newline boundaries so workers parse complete records.

The chunking contract is:

- Empty input returns no work.
- `thread_count == 0` is normalized to one worker.
- `thread_count` may be greater than the number of lines.
- Every byte belongs to exactly one chunk.
- Every complete line is parsed exactly once.
- A final line without `\n` is still included.

Workers receive `(begin, end)` offsets into the original input. They do not allocate a copied string for each chunk.

Chunk computation scans forward only from approximate split points to the next line start. The resulting chunk vector reserves space for the expected worker count, but the input itself is not copied.

## Aggregation

Each worker builds a private `LocalStats`:

- total, valid, invalid, and error counts.
- endpoint counts.
- IP counts.
- status-code counts.
- latency samples.

Because these structures are private to one worker, the hot parse loop does not need a global mutex around maps or vectors. After all futures complete, the main thread merges the local results into one `LocalStats` and finalizes an `AnalysisResult`.

Each `LocalStats` reserves capacity from an estimated line count based on input bytes. The estimate avoids an extra full pre-scan while reducing common vector and hash-table growth during parsing. Status maps reserve a small fixed capacity because the status-code domain is bounded.

Merging reserves target map and latency-vector capacity before appending source data. New string keys are moved from worker-local maps where possible, and duplicate keys are counted into the existing target entry. Latencies are inserted in bulk rather than pushed one at a time.

Finalization computes:

- top endpoints and IPs by count descending, then key ascending for ties.
- status counts sorted by numeric status code.
- average latency.
- p50, p95, and p99 using nearest-rank percentiles.
- elapsed time, throughput, and thread count.

Top-K selection uses partial sorting when the map has more entries than the requested K, so normal top-5 reporting does not require fully ordering every endpoint or IP. Percentiles sort the owned latency vector once during finalization and reuse that sorted order for p50, p95, and p99. The public percentile helper still sorts its input copy for standalone use.

The deterministic sort rules make single-threaded and parallel results comparable, even when unordered maps produce different iteration orders internally.

False sharing is not currently a meaningful risk because workers return private `LocalStats` objects through futures instead of writing into adjacent shared result slots during parsing. No cache-line padding is used without evidence that it helps.

## WASM Bridge

The WebAssembly boundary is a small C ABI in `src/wasm/bindings.cpp`:

```cpp
const char* pll_analyze_json(const char* input, int thread_count);
void pll_free_string(const char* ptr);
```

JavaScript copies a UTF-8 log string into WASM memory, calls `pll_analyze_json`, converts the returned pointer back to a JavaScript string, then frees both the input allocation and the returned output string. Successful calls return:

```json
{"ok":true,"result":{}}
```

Failures return:

```json
{"ok":false,"error":"message"}
```

The returned JSON string is allocated with `malloc` so JavaScript can release it through `pll_free_string`.

## Deployment Constraints

The browser demo uses Emscripten pthreads. Browser pthread support depends on `SharedArrayBuffer`, and modern browsers expose `SharedArrayBuffer` only when the page is cross-origin isolated.

Cloudflare Pages applies the required headers from `web/dist/_headers`:

```text
/*
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  Cross-Origin-Resource-Policy: same-origin
```

These headers are why the frontend avoids CDN scripts, remote fonts, and third-party assets. External resources without compatible COEP/CORP headers can be blocked by the browser and can prevent the demo from running reliably.

Do not test the pthread demo through `file://`; local files do not receive deployment headers. Use Cloudflare Pages or a local static server configured to send COOP/COEP headers, then verify `crossOriginIsolated` is `true` in the browser console.
