const hardwareThreads = Math.max(1, navigator.hardwareConcurrency || 8);
const maxSliderThreads = Math.max(1, hardwareThreads);

const state = {
  logText: "",
  worker: null,
  nextRequestId: 1,
  pending: new Map(),
  busy: false,
};

const elements = {
  isolationPill: document.querySelector("#isolation-pill"),
  hardwarePill: document.querySelector("#hardware-pill"),
  runtimeWarning: document.querySelector("#runtime-warning"),
  fileInput: document.querySelector("#file-input"),
  inputSize: document.querySelector("#input-size"),
  lineCount: document.querySelector("#line-count"),
  seed: document.querySelector("#seed"),
  threadCount: document.querySelector("#thread-count"),
  threadValue: document.querySelector("#thread-value"),
  generateButton: document.querySelector("#generate-button"),
  analyzeButton: document.querySelector("#analyze-button"),
  compareButton: document.querySelector("#compare-button"),
  benchmarkButton: document.querySelector("#benchmark-button"),
  statusLine: document.querySelector("#status-line"),
  progress: document.querySelector("#progress"),
  wallTime: document.querySelector("#wall-time"),
  metricTotal: document.querySelector("#metric-total"),
  metricValid: document.querySelector("#metric-valid"),
  metricInvalid: document.querySelector("#metric-invalid"),
  metricErrors: document.querySelector("#metric-errors"),
  metricElapsed: document.querySelector("#metric-elapsed"),
  metricThroughput: document.querySelector("#metric-throughput"),
  metricAvg: document.querySelector("#metric-avg"),
  metricPercentiles: document.querySelector("#metric-percentiles"),
  statusCounts: document.querySelector("#status-counts"),
  topEndpoints: document.querySelector("#top-endpoints"),
  topIps: document.querySelector("#top-ips"),
  benchmarkBody: document.querySelector("#benchmark-body"),
  benchmarkNote: document.querySelector("#benchmark-note"),
};

const methods = [
  ["GET", 65],
  ["POST", 20],
  ["PUT", 10],
  ["DELETE", 5],
];

const paths = [
  ["/api/users", 18],
  ["/api/orders", 15],
  ["/api/products", 14],
  ["/api/cart", 10],
  ["/api/search", 12],
  ["/api/auth/login", 8],
  ["/api/auth/logout", 5],
  ["/health", 8],
  ["/metrics", 4],
  ["/static/app.js", 6],
];

const statuses = [
  [200, 70],
  [201, 6],
  [204, 5],
  [301, 3],
  [400, 3],
  [401, 2],
  [403, 1],
  [404, 4],
  [429, 1],
  [500, 2],
  [502, 1],
  [503, 2],
];

function xorshift32(seed) {
  let value = seed >>> 0;
  if (value === 0) {
    value = 0x9e3779b9;
  }
  return () => {
    value ^= value << 13;
    value ^= value >>> 17;
    value ^= value << 5;
    return (value >>> 0) / 4294967296;
  };
}

function randomInt(random, min, max) {
  return min + Math.floor(random() * (max - min + 1));
}

function chooseWeighted(random, choices) {
  const total = choices.reduce((sum, item) => sum + item[1], 0);
  let selected = randomInt(random, 1, total);
  for (const [value, weight] of choices) {
    selected -= weight;
    if (selected <= 0) {
      return value;
    }
  }
  return choices[choices.length - 1][0];
}

function pad2(value) {
  return String(value).padStart(2, "0");
}

function timestampForLine(index) {
  const date = new Date(Date.UTC(2026, 5, 6, 0, 0, index + Math.floor(index / 30)));
  return `${date.getUTCFullYear()}-${pad2(date.getUTCMonth() + 1)}-${pad2(date.getUTCDate())}T${pad2(date.getUTCHours())}:${pad2(date.getUTCMinutes())}:${pad2(date.getUTCSeconds())}Z`;
}

function makeIp(random) {
  return `10.${randomInt(random, 0, 255)}.${randomInt(random, 0, 255)}.${randomInt(random, 1, 254)}`;
}

function makeLatency(random) {
  const bucket = randomInt(random, 1, 100);
  if (bucket <= 88) {
    return randomInt(random, 5, 120);
  }
  if (bucket <= 98) {
    return randomInt(random, 121, 800);
  }
  return randomInt(random, 801, 3000);
}

async function generateLogs(lineCount, seed) {
  const random = xorshift32(seed);
  const chunks = [];
  const batchSize = 10000;

  elements.progress.hidden = false;
  elements.progress.value = 0;

  for (let start = 0; start < lineCount; start += batchSize) {
    const end = Math.min(lineCount, start + batchSize);
    let chunk = "";
    for (let index = start; index < end; index += 1) {
      chunk += `${timestampForLine(index)} ${makeIp(random)} ${chooseWeighted(random, methods)} ${chooseWeighted(random, paths)} ${chooseWeighted(random, statuses)} ${makeLatency(random)}\n`;
    }
    chunks.push(chunk);
    elements.progress.value = Math.round((end / lineCount) * 100);
    elements.statusLine.textContent = `Generated ${end.toLocaleString()} of ${lineCount.toLocaleString()} lines.`;
    await new Promise((resolve) => setTimeout(resolve, 0));
  }

  elements.progress.hidden = true;
  return chunks.join("");
}

function formatNumber(value) {
  return Number(value || 0).toLocaleString();
}

function formatFixed(value, digits = 3) {
  return Number(value || 0).toFixed(digits);
}

function formatBytes(bytes) {
  if (!bytes) {
    return "No log loaded";
  }
  const mib = bytes / (1024 * 1024);
  return `${bytes.toLocaleString()} bytes (${mib.toFixed(3)} MiB)`;
}

function setBusy(isBusy, message) {
  state.busy = isBusy;
  for (const button of [
    elements.generateButton,
    elements.analyzeButton,
    elements.compareButton,
    elements.benchmarkButton,
  ]) {
    button.disabled = isBusy;
  }
  elements.fileInput.disabled = isBusy;
  elements.lineCount.disabled = isBusy;
  elements.seed.disabled = isBusy;
  elements.threadCount.disabled = isBusy;
  if (message) {
    elements.statusLine.textContent = message;
  }
}

function updateRuntimeStatus() {
  const isolated = Boolean(window.crossOriginIsolated);
  elements.isolationPill.textContent = `Isolation: ${isolated ? "enabled" : "disabled"}`;
  elements.isolationPill.classList.toggle("ok", isolated);
  elements.isolationPill.classList.toggle("warn", !isolated);
  elements.hardwarePill.textContent = `Hardware threads: ${hardwareThreads}`;
  elements.runtimeWarning.hidden = isolated;
  elements.threadCount.max = String(maxSliderThreads);
  elements.threadCount.value = String(Math.min(4, maxSliderThreads));
  elements.threadValue.textContent = elements.threadCount.value;
}

function updateInputSize() {
  elements.inputSize.textContent = formatBytes(new TextEncoder().encode(state.logText).length);
}

function ensureLogText() {
  if (!state.logText) {
    throw new Error("Load or generate logs before analyzing.");
  }
}

function createWorker() {
  if (state.worker) {
    return state.worker;
  }

  const worker = new Worker("analyzer.worker.js");
  worker.onmessage = (event) => {
    const requestId = event.data && event.data.requestId;
    const pending = state.pending.get(requestId);
    if (!pending) {
      return;
    }
    state.pending.delete(requestId);
    if (!event.data.ok) {
      pending.reject(new Error(event.data.error || "Worker analysis failed."));
      return;
    }
    pending.resolve(event.data);
  };
  worker.onerror = (event) => {
    for (const pending of state.pending.values()) {
      pending.reject(new Error(event.message || "Worker failed to load. Build the WASM files first."));
    }
    state.pending.clear();
    worker.terminate();
    if (state.worker === worker) {
      state.worker = null;
    }
  };
  state.worker = worker;
  return worker;
}

function analyzeInWorker(logText, threads) {
  const worker = createWorker();
  const requestId = state.nextRequestId;
  state.nextRequestId += 1;

  return new Promise((resolve, reject) => {
    state.pending.set(requestId, { resolve, reject });
    worker.postMessage({
      requestId,
      type: "analyze",
      logText,
      threads,
    });
  });
}

function renderResult(result, wallTimeMs) {
  if (!result || !result.ok || !result.result) {
    throw new Error("Malformed analyzer response.");
  }

  const metrics = result.result;
  elements.metricTotal.textContent = formatNumber(metrics.total_lines_seen);
  elements.metricValid.textContent = formatNumber(metrics.valid_lines);
  elements.metricInvalid.textContent = formatNumber(metrics.invalid_lines);
  elements.metricErrors.textContent = formatNumber(metrics.error_count);
  elements.metricElapsed.textContent = formatFixed(metrics.elapsed_ms);
  elements.metricThroughput.textContent = formatFixed(metrics.throughput_mb_per_sec);
  elements.metricAvg.textContent = `${formatFixed(metrics.average_latency_ms)} ms`;
  elements.metricPercentiles.textContent = `${formatNumber(metrics.p50_latency_ms)} / ${formatNumber(metrics.p95_latency_ms)} / ${formatNumber(metrics.p99_latency_ms)} ms`;
  elements.wallTime.textContent = `JS wall time: ${formatFixed(wallTimeMs)} ms`;

  elements.statusCounts.innerHTML = "";
  for (const item of metrics.status_counts || []) {
    const row = document.createElement("tr");
    row.innerHTML = `<td>${item.status}</td><td>${formatNumber(item.count)}</td>`;
    elements.statusCounts.appendChild(row);
  }

  renderRankList(elements.topEndpoints, metrics.top_endpoints || [], "endpoint");
  renderRankList(elements.topIps, metrics.top_ips || [], "ip");
}

function renderRankList(target, items, key) {
  target.innerHTML = "";
  if (items.length === 0) {
    const item = document.createElement("li");
    item.textContent = "none";
    target.appendChild(item);
    return;
  }

  for (const entry of items) {
    const item = document.createElement("li");
    const label = document.createElement("span");
    label.textContent = entry[key];
    const count = document.createElement("strong");
    count.textContent = formatNumber(entry.count);
    item.append(label, count);
    target.appendChild(item);
  }
}

async function runAnalysis(threads) {
  ensureLogText();
  const start = performance.now();
  const response = await analyzeInWorker(state.logText, threads);
  const wallTime = performance.now() - start;
  renderResult(response, wallTime);
  return { response, wallTime };
}

function setStatusFromError(error) {
  elements.statusLine.textContent = error instanceof Error ? error.message : String(error);
}

async function handleGenerate() {
  try {
    const lineCount = Math.max(1, Number.parseInt(elements.lineCount.value, 10) || 100000);
    const seed = Number.parseInt(elements.seed.value, 10) || 42;
    setBusy(true, "Generating sample logs...");
    state.logText = await generateLogs(lineCount, seed);
    updateInputSize();
    elements.statusLine.textContent = `Generated ${lineCount.toLocaleString()} deterministic log lines.`;
  } catch (error) {
    setStatusFromError(error);
  } finally {
    setBusy(false);
  }
}

async function handleAnalyze() {
  try {
    setBusy(true, "Analyzing logs...");
    const threads = Number.parseInt(elements.threadCount.value, 10);
    await runAnalysis(threads);
    elements.statusLine.textContent = `Analysis complete with ${threads} thread${threads === 1 ? "" : "s"}.`;
  } catch (error) {
    setStatusFromError(error);
  } finally {
    setBusy(false);
  }
}

async function handleCompare() {
  try {
    setBusy(true, "Comparing single-thread and selected-thread analysis...");
    const selectedThreads = Number.parseInt(elements.threadCount.value, 10);
    const single = await runAnalysis(1);
    const parallel = await runAnalysis(selectedThreads);
    const singleMs = single.response.result.elapsed_ms;
    const parallelMs = parallel.response.result.elapsed_ms;
    const speedup = parallelMs > 0 ? singleMs / parallelMs : 0;
    elements.statusLine.textContent = `Compare complete: 1 thread ${formatFixed(singleMs)} ms, ${selectedThreads} threads ${formatFixed(parallelMs)} ms, ${formatFixed(speedup)}x speedup.`;
  } catch (error) {
    setStatusFromError(error);
  } finally {
    setBusy(false);
  }
}

function benchmarkThreads() {
  return [1, 2, 4, 8].filter((threads) => threads <= maxSliderThreads);
}

async function handleBenchmark() {
  try {
    ensureLogText();
    setBusy(true, "Running benchmark...");
    const rows = [];
    let baselineMs = 0;
    const threadSet = benchmarkThreads();

    for (const threads of threadSet) {
      elements.statusLine.textContent = `Benchmarking ${threads} thread${threads === 1 ? "" : "s"}...`;
      const start = performance.now();
      const response = await analyzeInWorker(state.logText, threads);
      const wallTime = performance.now() - start;
      if (!response.ok || !response.result) {
        throw new Error(response.error || "Malformed benchmark response.");
      }
      if (threads === 1) {
        baselineMs = response.result.elapsed_ms;
      }
      rows.push({
        threads,
        elapsedMs: response.result.elapsed_ms,
        throughput: response.result.throughput_mb_per_sec,
        speedup: baselineMs > 0 ? baselineMs / response.result.elapsed_ms : 1,
        wallTime,
      });
    }

    renderBenchmark(rows);
    elements.statusLine.textContent = "Benchmark complete.";
  } catch (error) {
    setStatusFromError(error);
  } finally {
    setBusy(false);
  }
}

function renderBenchmark(rows) {
  elements.benchmarkBody.innerHTML = "";
  const bestSpeedup = Math.max(1, ...rows.map((row) => row.speedup));

  for (const row of rows) {
    const tr = document.createElement("tr");
    const barWidth = Math.max(6, (row.speedup / bestSpeedup) * 100);
    tr.innerHTML = `
      <td>${row.threads}</td>
      <td>${formatFixed(row.elapsedMs)}</td>
      <td>${formatFixed(row.throughput)}</td>
      <td>${formatFixed(row.speedup)}x</td>
      <td><div class="bar-track"><span style="width: ${barWidth}%"></span></div></td>
    `;
    elements.benchmarkBody.appendChild(tr);
  }

  elements.benchmarkNote.textContent = `Last run: ${rows.length} thread configuration${rows.length === 1 ? "" : "s"}.`;
}

elements.fileInput.addEventListener("change", async () => {
  const file = elements.fileInput.files && elements.fileInput.files[0];
  if (!file) {
    return;
  }

  try {
    setBusy(true, `Reading ${file.name}...`);
    state.logText = await file.text();
    updateInputSize();
    elements.statusLine.textContent = `Loaded ${file.name}.`;
  } catch (error) {
    setStatusFromError(error);
  } finally {
    setBusy(false);
  }
});

elements.threadCount.addEventListener("input", () => {
  elements.threadValue.textContent = elements.threadCount.value;
});

elements.generateButton.addEventListener("click", handleGenerate);
elements.analyzeButton.addEventListener("click", handleAnalyze);
elements.compareButton.addEventListener("click", handleCompare);
elements.benchmarkButton.addEventListener("click", handleBenchmark);

updateRuntimeStatus();
updateInputSize();
