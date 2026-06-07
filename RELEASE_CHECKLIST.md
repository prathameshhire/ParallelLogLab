# Release Checklist

Date: 2026-06-07

## Verification Summary

- Native build script: environment-blocked locally. `bash scripts/build_native.sh` resolves to the Windows WSL shim at `C:\Windows\System32\bash.exe`, no WSL distribution is installed, and `cmake` is not on PATH.
- Native fallback verification: passed with the available MinGW C++ toolchain. The parser, analyzer, thread pool, and parallel tests all pass.
- CLI smoke test: passed. `pll --help` prints the documented command structure.
- Generator smoke test: passed. `pll_log_generator --lines 3 --seed 1` prints valid log-format lines.
- Web JavaScript syntax: passed for `web/src/app.js`, `web/src/analyzer.worker.js`, and `web/dist/app.js`.
- WASM binding syntax: passed with a native compiler syntax-only check. Full Emscripten build still requires `em++`.

## Pre-Release Checks

| Area | Status | Notes |
| --- | --- | --- |
| Native build command | Environment-blocked locally | The command is correct in `scripts/build_native.sh` and `.github/workflows/native-ci.yml`; run it in GitHub Actions, WSL, Linux, or a shell with CMake available. |
| Native tests | Pass by fallback compiler | `pll_tests` passed: parser, analyzer, thread pool, parallel. |
| Script portability | Pass | Scripts use `#!/usr/bin/env bash`, `set -euo pipefail`, clear root-directory handling, and helpful missing-tool messages. |
| README commands | Pass | Commands match `pll`, `pll_log_generator`, `scripts/build_native.sh`, `scripts/build_wasm.sh`, and Cloudflare output path `web/dist`. |
| Deployment docs | Pass | `docs/deployment.md` documents `web/dist`, `web/dist/_headers`, COOP/COEP requirements, and common failure modes. |
| `.gitignore` | Pass | Build folders, `.emsdk/`, generated logs, and `sample-data/*` are ignored while `sample-data/.gitkeep` remains included. Source files are not ignored. |
| Large generated logs | Pass | `sample-data/sample_100k.log` and `sample-data/sample_1k.log` exist locally but are ignored. No generated logs are tracked. |
| Web CDN dependencies | Pass | `web/src` has no CDN, remote script, remote font, or remote asset dependency. |
| Frontend missing WASM handling | Pass | Worker reports a useful error if `parallel_log_lab.js` cannot load or if module initialization fails. |
| Frontend worker failure handling | Pass | Pending requests are rejected, the failed worker is terminated, and a later action can create a fresh worker. |
| Frontend analysis exception handling | Pass | Worker catches analysis and JSON parsing failures and posts `{ ok:false, error }`; UI displays the error. |
| Frontend cross-origin isolation warning | Pass | UI displays `crossOriginIsolated` status and warns when browser pthread requirements are not met. |
| Thread pool detached threads | Pass | No `detach()` calls exist. |
| Thread pool joins | Pass | Destructor calls `shutdown()`, and shutdown joins worker threads after accepted tasks drain. |
| Thread pool waiting | Pass | Workers block on `std::condition_variable`; no busy waiting or sleep-based tests. |
| Thread pool futures | Pass | `submit` uses `std::packaged_task`; task exceptions propagate through `future.get()`. |
| Analyzer global mutable state | Pass | Analyzer uses local state and constants only; no global mutable analysis state. |
| Analyzer hot-loop locking | Pass | Workers write to private `LocalStats`; there is no global map mutex per parsed line. |
| Single vs parallel correctness | Pass | Tests compare results while ignoring runtime-only fields across multiple chunk/thread scenarios. |
| JSON escaping | Pass | Tests cover quotes, backslashes, newlines, tabs, and control characters. |
| Cloudflare `_headers` | Pass | `web/src/_headers` and `web/dist/_headers` contain the required `/*` rule and COOP/COEP/CORP headers. |
| CI readiness | Pass | Native and optional WASM workflows require no Cloudflare secrets. WASM CI installs pinned emsdk via `INSTALL_EMSDK=1`. |

## Fixes Made During Review

- Hardened `web/src/app.js` worker error handling so a failed worker is terminated and cleared from state.
- Applied the same worker error recovery fix to `web/dist/app.js` so the current deployable static copy matches source.

## Known Limitations

- Input is read into memory.
- Browser version copies input into WASM memory.
- Very large logs may hit browser memory limits.
- Benchmark results depend on machine/browser.
- Full WASM build requires Emscripten `em++` on PATH or `INSTALL_EMSDK=1` in the Cloudflare/GitHub build environment.

## Push Readiness

The repository is ready to push for remote CI validation. Before pushing, stage source, docs, scripts, workflows, and static web files, while leaving ignored generated logs out of the commit.
