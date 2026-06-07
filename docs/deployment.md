# Deployment

ParallelLogLab deploys as a static Cloudflare Pages site from `web/dist`.

## Local Build

Install and activate Emscripten, then run:

```bash
bash scripts/build_wasm.sh
```

The build copies the plain HTML, CSS, JavaScript, worker, and `_headers` files into `web/dist`, then compiles the C++ analyzer and WebAssembly bindings into:

```text
web/dist/parallel_log_lab.js
web/dist/parallel_log_lab.wasm
```

Emscripten may also emit pthread worker/helper files. They should remain in `web/dist` with the generated JavaScript and WASM.

## Cloudflare Pages Settings

Use these Cloudflare Pages project settings:

```text
Build command: bash scripts/cloudflare_build.sh
Build output directory: web/dist
```

If the Pages build image already has Emscripten, the build script uses it. If `em++` is missing, the script prints setup instructions and fails clearly.

For build environments where installing tools during the build is acceptable, set:

```text
INSTALL_EMSDK=1
```

The script will clone emsdk into `.emsdk`, install the pinned version from `EMSDK_VERSION` or the script default, activate it, and then run `scripts/build_wasm.sh`.

## Required Headers

Pthread-enabled WebAssembly requires browser cross-origin isolation. Cloudflare Pages reads headers from `web/dist/_headers`, which must contain:

```text
/*
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  Cross-Origin-Resource-Policy: same-origin
```

These headers allow `SharedArrayBuffer`, which Emscripten pthreads need.

## Browser Verification

After deployment, open the site in a browser and run this in the console:

```js
crossOriginIsolated
```

The value should be `true`. The demo UI also displays the current isolation state.

## Common Failure Modes

- Missing `_headers`: `crossOriginIsolated` is `false`, pthreads fail, or `SharedArrayBuffer` is unavailable.
- External CDN asset blocked by COEP: third-party scripts, fonts, or images can fail unless they send compatible headers. ParallelLogLab intentionally uses no CDN dependencies.
- Browser opened via `file://`: cross-origin isolation headers are not applied. Serve `web/dist` through a local server or deploy to Cloudflare Pages.
- `em++` not installed in the build environment: `scripts/cloudflare_build.sh` fails with installation instructions. Use `INSTALL_EMSDK=1` only when the environment may install tools during build.
- Generated WASM artifacts missing from `web/dist`: rerun `bash scripts/build_wasm.sh` and confirm `parallel_log_lab.js`, `parallel_log_lab.wasm`, and any Emscripten helper files are present.
