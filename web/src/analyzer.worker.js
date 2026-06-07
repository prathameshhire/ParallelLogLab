let modulePromise = null;

function loadModule() {
  if (!modulePromise) {
    try {
      importScripts("parallel_log_lab.js");
    } catch (error) {
      throw new Error("Unable to load parallel_log_lab.js. Run bash scripts/build_wasm.sh and serve web/dist from a local server.");
    }

    if (typeof createParallelLogLabModule !== "function") {
      throw new Error("parallel_log_lab.js did not expose createParallelLogLabModule.");
    }

    modulePromise = createParallelLogLabModule({
      locateFile(path) {
        return path;
      },
    });
  }
  return modulePromise;
}

function analyzeWithModule(Module, logText, threads) {
  const bytes = Module.lengthBytesUTF8(logText) + 1;
  const ptr = Module._malloc(bytes);
  if (!ptr) {
    throw new Error("failed to allocate WASM input buffer");
  }

  let resultPtr = 0;
  try {
    Module.stringToUTF8(logText, ptr, bytes);
    resultPtr = Module._pll_analyze_json(ptr, threads);
    if (!resultPtr) {
      throw new Error("WASM analyzer returned a null result pointer");
    }
    const jsonText = Module.UTF8ToString(resultPtr);
    const parsed = JSON.parse(jsonText);
    if (!parsed || typeof parsed !== "object") {
      throw new Error("WASM analyzer returned a malformed response");
    }
    return parsed;
  } finally {
    if (resultPtr) {
      Module._pll_free_string(resultPtr);
    }
    Module._free(ptr);
  }
}

self.onmessage = async (event) => {
  const requestId = event.data && event.data.requestId;

  try {
    if (!event.data || event.data.type !== "analyze") {
      throw new Error("expected message: { type: \"analyze\", logText, threads }");
    }

    const Module = await loadModule();
    const result = analyzeWithModule(
      Module,
      String(event.data.logText || ""),
      Number(event.data.threads || 1)
    );

    self.postMessage({
      requestId,
      ...result,
    });
  } catch (error) {
    self.postMessage({
      requestId,
      ok: false,
      error: error instanceof Error ? error.message : String(error),
    });
  }
};
