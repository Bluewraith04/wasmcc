// The wasmcc playground.
//
// This file is also the worked example of using wasmcc in a web page. The parts that use wasmcc
// are marked "wasmcc:"; everything else is the editor and the page.
//
//   1. Create the compiler once:          wasmccCreateCompiler({ language })
//   2. Compile the project on every Run:  compiler.compile({ files, args })
//   3. Run the result:                    runner.worker.mjs: wasmccCreateHost() + runMain(), then
//                                         startFrameLoop() for programs that draw with sys_on_frame()
//
// All URLs are relative to this file, so the site works at a domain root or under a sub-path
// (for example https://<user>.github.io/wasmcc/playground/).
import "./old_name.mjs"; // first: the settings below may come from the old name
import { exportStandaloneHtml, wasmccCreateCompiler } from "../wasmcc/wasmcc_embed.mjs";
import { wasmccAttachInput, wasmccCreateAudio } from "../wasmcc/wasmcc_host.mjs";
import { wasmcc_vfs } from "./vfs.mjs";
import { createEditor } from "./editor.mjs";
import { createFilesUi, downloadBlob } from "./files.mjs";
import { renderMemoryView } from "./memview.mjs";
import { isSource, projectLanguage, STARTERS } from "./languages.mjs";

const $ = (id) => document.getElementById(id);
const SETTINGS_KEY = "wasmcc-playground";

// ---------------------------------------------------------------------------------------------
// Settings kept between visits (the files themselves are kept by the vfs).

const settings = Object.assign(
    { hot: false, offline: false, layout: "", split: 0.4, filesOpen: false },
    (() => { try { return JSON.parse(localStorage.getItem(SETTINGS_KEY)) || {}; } catch { return {}; } })(),
);
for (const old of ["stdin", "example", "examplesOpen"]) delete settings[old]; // no longer used
if (settings.layout === "side") settings.layout = ""; // was the default; now the window decides until the user does
const saveSettings = () => { try { localStorage.setItem(SETTINGS_KEY, JSON.stringify(settings)); } catch { /* storage blocked */ } };

// C and C++ each have a project of their own. settings holds the open one's values; the other's wait in settings.saved.
const FOLDERS = { "c": "wasmcc_project", "c++": "wasmcc_project_cpp" };
const newProject = (lang) => ({ flags: STARTERS[lang].flags, name: "My project", active: "", tabs: [], folders: [], collapsed: [], pristine: "" });

/** A short hash of the project files, to tell whether the user changed the project. */
function filesHash(files) {
    let h = 2166136261;
    const s = JSON.stringify(Object.entries(files).sort());
    for (let i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619);
    return (h >>> 0).toString(16);
}

const vfs = new wasmcc_vfs();
const currentFiles = () => Object.fromEntries(vfs.listFiles().map((f) => [f, vfs.readFile(f)]));
const isDirty = () => vfs.listFiles().length > 0 && filesHash(currentFiles()) !== settings.pristine;

// ---------------------------------------------------------------------------------------------
// wasmcc: the compilers. Each is created when a project first needs it and reused for every compile.
// language "c" loads wasmcc.wasm; "c++" loads wasmcc++.wasm, which is larger and also compiles C. Both
// and packs/manifest.json come from next to wasmcc_embed.mjs (here ../wasmcc/).
// useWorker compiles in a Web Worker, so a large file does not freeze the page.

const compilers = new Map(); // language -> promise of the compiler
function compilerFor(language) {
    if (!compilers.has(language)) {
        const loading = wasmccCreateCompiler({ language, useWorker: true });
        compilers.set(language, loading);
        loading.catch(() => compilers.delete(language)); // the next Run tries again
    }
    return compilers.get(language);
}
/** Gets a compiler; the page says so when that takes longer than a moment. */
async function loadCompiler(language) {
    let shown = false;
    const timer = setTimeout(() => {
        shown = true;
        setRunState("loading");
        $("output-idle").textContent = `Loading the ${language === "c++" ? "C++" : "C"} compiler…`;
        $("output-idle").hidden = false;
    }, 150);
    try { return await compilerFor(language); } finally {
        clearTimeout(timer);
        if (shown) setRunState("run");
        $("output-idle").textContent = "Press Run to compile and run.";
        $("output-idle").hidden = hasRun;
    }
}
const projectFlags = () => (settings.flags || "").trim().split(/\s+/).filter(Boolean);
const currentLanguage = () => (settings.lang === "c++" ? "c++" : projectLanguage(vfs.listFiles(), projectFlags()));

/** Compiles every C and C++ file of the project; returns the compiler's result plus the time taken. */
async function compileProject() {
    const failed = (message) => ({ ok: false, wasm: null, ms: 0, diags: [], stderr: `wasmcc: error: ${message}\n` });
    const language = currentLanguage();
    let compiler;
    try {
        compiler = await loadCompiler(language);
    } catch (err) {
        return failed(`the compiler could not be loaded: ${err.message}`);
    }
    // wasmcc: the compiler reads files from this map instead of the disk. Paths are absolute;
    // the project lives under /project so that #include "util.h" finds its neighbours.
    const files = vfs.toVirtualFilesMap("/project");
    const sources = vfs.listFiles().filter(isSource).map((f) => `/project/${f}`);
    if (!sources.length) return failed("the project has no .c or .cpp files");
    const args = [...projectFlags(), "-I", "/project", ...sources, "-o", "/out.wasm"];
    const t0 = performance.now();
    // wasmcc: compile() returns { ok, rc, wasm, diags, stderr }. If a source includes a power
    // pack header (wasm_simd.h, wasm_gpu.h, webgpu.h) the pack is fetched first, once.
    try {
        return { ...(await compiler.compile({ files, args })), ms: performance.now() - t0 };
    } catch (err) {
        return failed(err.message);
    }
}

// ---------------------------------------------------------------------------------------------
// Running programs. Every program runs in a Worker (runner.worker.mjs), so a program that never
// ends cannot freeze the page and Stop always works.

let stopCurrent = () => {};
let sound = null; // the player of the last program; its sound may outlast the program

const CALLS_SHOWN = 20; // functions listed after a trap

/** Runs a compiled program; resolves to the worker's last message, with trap for the text of a trap. */
async function runProgram(wasmBytes, out) {
    stopCurrent();
    sound?.close();
    const mod = await WebAssembly.compile(wasmBytes);
    const imports = new Set(WebAssembly.Module.imports(mod).map((i) => i.module));
    const draws = imports.has("wasmcc_gfx") || imports.has("wasmcc_gpu") || imports.has("wasmcc_webgpu");
    const wantMemory = hasDebug(projectFlags());
    showTab("canvas", draws);
    showTab("memory", wantMemory);

    const worker = new Worker(new URL("./runner.worker.mjs", import.meta.url), { type: "module" });
    // wasmcc: only a page can play sound, so the worker sends it here.
    const player = wasmccCreateAudio({ onPlayed: (frames) => worker.postMessage({ type: "played", frames }) });
    sound = player;
    let canvas = null, offscreen = null, detachInput = () => {};
    let size = [320, 240];
    if (draws) {
        // A fresh canvas per run: a canvas that has given out a 2D context cannot give a WebGPU one.
        // The worker draws to it through an OffscreenCanvas; the page keeps the element.
        canvas = document.createElement("canvas");
        canvas.id = "canvas";
        canvas.width = size[0];
        canvas.height = size[1];
        canvas.tabIndex = 0;
        $("canvas-slot").replaceChildren(canvas);
        selectTab("canvas");
        if (focusInput) canvas.focus({ preventScroll: true });
        offscreen = canvas.transferControlToOffscreen();
        // wasmcc: wasmccAttachInput only needs these two functions, so input can be posted to the worker.
        detachInput = wasmccAttachInput(canvas, {
            pushEvent: (...args) => worker.postMessage({ type: "input", args }),
            setGamepads: (pads) => worker.postMessage({ type: "gamepads", pads }),
        }, { size: () => size });
    }

    // Interactive stdin: lines typed in the terminal go to the service worker, which answers the
    // worker's blocking request for input (see sw.js and runner.worker.mjs). Without a service
    // worker (the first moments of a first visit, or a browser that blocks them) input is empty.
    const runId = `${Date.now().toString(36)}-${Math.random().toString(36).slice(2)}`;
    const sw = navigator.serviceWorker?.controller || null;
    const stdinUrl = sw ? new URL("__stdin", location.href).href : null;
    const sendStdin = (msg) => sw?.postMessage({ type: "STDIN", run: runId, ...msg });

    return new Promise((resolve) => {
        let finished = false, killTimer = 0;
        const finish = (result) => {
            if (finished) return;
            finished = true;
            clearTimeout(killTimer);
            worker.terminate();
            detachInput();
            if (result.stopped || result.trap) player.close(); // otherwise the sound plays to its end
            out.inputDone();
            sendStdin({ end: true });
            stopCurrent = () => {};
            resolve(result);
        };
        // Stop asks the worker to end its frame loop, which keeps the memory for the Memory tab.
        // A program busy inside main (or waiting for input) cannot answer, so the worker is ended
        // after a short wait.
        stopCurrent = () => {
            worker.postMessage({ type: "stop" });
            if (!killTimer) killTimer = setTimeout(() => finish({ status: null, stopped: true }), 300);
        };
        out.running();
        out.inputStart({ send: (text) => sendStdin({ text }), eof: () => sendStdin({ eof: true }), stop: () => stopCurrent() });
        worker.onmessage = ({ data }) => {
            if (data.type === "stdout" || data.type === "stderr") out.write(data.text, data.type);
            else if (data.type === "stdin-wait") out.waiting(focusInput);
            else if (data.type === "stdin-none") out.noInput();
            else if (data.type === "audio") player[data.call](...data.args);
            else if (data.type === "resize") size = [data.w, data.h];
            else if (data.type === "exit") finish(data);
            else if (data.type === "trap") finish({ ...data, status: null, trap: data.message });
        };
        worker.onerror = (e) => finish({ status: null, trap: e.message || "the runner failed to start" });
        // wasmcc: the program reads stdin through the host's stdin callback (in the worker).
        worker.postMessage({ type: "run", wasm: wasmBytes, stdinUrl, runId, wantMemory, canvas: offscreen },
            offscreen ? [offscreen] : []);
    });
}


// ---------------------------------------------------------------------------------------------
// The page: editor, files, the two projects, tabs and output.

const editor = createEditor($("editor"), {
    onChange: (path, text) => {
        vfs.writeFile(path, text);
        scheduleHotReload();
    },
    onRun: () => run(),
});

const files = createFilesUi({
    vfs, editor, settings, save: saveSettings, isDirty, useLanguage,
    status: toast,
    onReplaced: (fileMap) => {
        settings.pristine = filesHash(fileMap);
        setView("code");
        resetResults();
        renderProject();
        saveSettings();
    },
});

/** Shows the open project's name, language and build options. */
function renderProject() {
    for (const el of document.querySelectorAll(".project-name")) el.textContent = settings.name;
    document.querySelector(`input[name="lang"][value="${settings.lang}"]`).checked = true;
    renderOptions();
}

/** Replaces the project with a new one. */
async function startProject() {
    stopCurrent();
    settings.flags = STARTERS[settings.lang].flags;
    await files.setProject(STARTERS[settings.lang].files);
}

let switching = Promise.resolve(); // a Run waits for a change of project to finish
/** Opens the C or the C++ project, keeping the other as it is. */
function useLanguage(lang) {
    switching = switching.then(async () => {
        if (lang === settings.lang) return;
        stopCurrent();
        for (const f of vfs.listFiles()) editor.close(f);
        editor.open("", "");
        const open = Object.fromEntries(Object.keys(newProject(lang)).map((k) => [k, settings[k]]));
        await vfs.open(FOLDERS[lang]);
        Object.assign(settings, newProject(lang), settings.saved?.[lang], { lang, saved: { ...settings.saved, [settings.lang]: open } });
        if (vfs.listFiles().length === 0) await startProject(); else files.reopen();
        setView("code");
        resetResults();
        renderProject();
        saveSettings();
    }).catch((err) => toast(`could not open the project: ${err.message}`));
    return switching;
}

// Tabs
// Tabs
const TABS = ["output", "diags", "canvas", "memory"];
function selectTab(name) {
    for (const t of TABS) {
        $(`tab-${t}`).setAttribute("aria-selected", String(t === name));
        $(`panel-${t}`).hidden = t !== name;
    }
}
function showTab(name, visible) {
    $(`tab-${name}`).hidden = !visible;
    if (!visible && $(`tab-${name}`).getAttribute("aria-selected") === "true") selectTab("output");
}
for (const t of TABS) $(`tab-${t}`).onclick = () => selectTab(t);

// Diagnostics: shown in their tab, underlined in the editor, and marked in the file tree and tabs.
let lastDiags = [];

/** The edit a suggested fix stands for, { from, to, text } in columns, or null when it is not a plain edit. */
function fixEdit(d) {
    const insert = /^insert '(.+)'$/.exec(d.fix || ""), rename = /^did you mean '(\w+)'\?$/.exec(d.fix || "");
    const line = (vfs.readFile(d.file) ?? "").split("\n")[d.line - 1];
    if (line === undefined || d.col - 1 > line.length || /[^\x00-\x7f]/.test(line.slice(0, d.col))) return null;
    if (insert) return { from: d.col, to: d.col, text: insert[1] };
    if (rename && /^\w+$/.test(line.substr(d.col - 1, d.length))) return { from: d.col, to: d.col + d.length, text: rename[1] };
    return null;
}

/** Opens a diagnostic's file at its place. */
function showPlace(d) {
    if (!d.file || vfs.readFile(d.file) === null) return false;
    setView("code");
    if (d.file !== settings.active) files.openFile(d.file);
    editor.goTo(d.line, d.col);
    return true;
}
const shortPath = (p) => (p || "").replace(/^\/project\//, "");
function showDiagnostics(diags) {
    lastDiags = diags.map((d) => ({ ...d, file: shortPath(d.file) }));
    const errors = lastDiags.filter((d) => d.severity === "error").length;
    showTab("diags", lastDiags.length > 0);
    $("diags-count").textContent = lastDiags.length;
    $("diags-count").classList.toggle("warn", errors === 0);
    $("view-badge").className = "pg-count";
    $("view-badge").textContent = errors;
    $("view-badge").hidden = errors === 0;
    $("diags").replaceChildren(...lastDiags.map((d) => {
        const li = document.createElement("li");
        li.className = d.severity;
        li.innerHTML = '<div class="head"><span class="sev"></span><button type="button" class="where"></button></div><div class="msg"></div>';
        li.querySelector(".sev").textContent = d.severity;
        li.querySelector(".where").textContent = `${d.file || "(command line)"}${d.line ? `:${d.line}:${d.col}` : ""}`;
        li.querySelector(".where").onclick = () => showPlace(d);
        li.querySelector(".msg").textContent = d.message;
        if (d.fix) {
            const fix = document.createElement("div");
            fix.className = "fix";
            fix.append(Object.assign(document.createElement("span"), { textContent: d.fix }));
            const edit = d.file && fixEdit(d);
            if (edit) {
                const b = Object.assign(document.createElement("button"), { type: "button", className: "pg-btn", textContent: "Apply fix" });
                b.onclick = () => {
                    if (!showPlace(d)) return;
                    editor.replace(d.line, edit.from, edit.to, edit.text);
                    run();
                };
                fix.append(b);
            }
            li.append(fix);
        }
        return li;
    }));
    // wasmcc: each diagnostic has file, line, col, severity, message and (often) fix.
    const byFile = {}, worst = {};
    for (const d of lastDiags) {
        if (!d.file) continue;
        (byFile[d.file] ||= []).push(d);
        if (d.severity === "error" || (d.severity === "warning" && !worst[d.file])) worst[d.file] = d.severity;
    }
    editor.setDiagnostics(byFile);
    files.setProblems(worst);
}

// Output: a terminal. The program's text, what the user typed (echoed inline, as in a console),
// the input line while the program runs, then one status line when it ends.
// Enter sends the line; Ctrl+D ends input; Ctrl+C (with nothing selected) stops the program.
const termInput = $("term-input");
let termHandlers = null; // { send, eof, stop } while a program runs
let focusInput = true;   // false for hot-reload runs, so typing in the editor is not interrupted

function sendTermLine(text) {
    if (!termHandlers) return;
    currentOut?.write(`${text}\n`, "stdin");
    termHandlers.send(`${text}\n`);
}
termInput.addEventListener("keydown", (e) => {
    if (!termHandlers) return;
    const ctrl = e.ctrlKey || e.metaKey;
    if (e.key === "Enter" && !ctrl && !e.shiftKey) {
        e.preventDefault();
        const text = termInput.textContent;
        termInput.textContent = "";
        sendTermLine(text);
    } else if (ctrl && e.key.toLowerCase() === "d") {
        e.preventDefault();
        const text = termInput.textContent;
        termInput.textContent = "";
        if (text) { currentOut?.write(text, "stdin"); termHandlers.send(text); }
        termHandlers.eof();
        termInput.hidden = true;
    } else if (ctrl && e.key.toLowerCase() === "c" && !getSelection().toString()) {
        e.preventDefault();
        currentOut?.write("^C\n", "stdin");
        termHandlers.stop();
    }
});
// Pasting several lines sends each complete line; the rest stays in the input line.
termInput.addEventListener("paste", (e) => {
    e.preventDefault();
    const lines = (termInput.textContent + (e.clipboardData?.getData("text/plain") || "")).split(/\r?\n/);
    termInput.textContent = lines.pop();
    for (const line of lines) sendTermLine(line);
    placeCaretAtEnd(termInput);
});
// Typing anything other than text (bold, line breaks from the browser) is kept out of the line.
termInput.addEventListener("input", () => {
    if (termInput.children.length) { termInput.textContent = termInput.textContent; placeCaretAtEnd(termInput); }
});
// A click anywhere in the output panel (but not a text selection) puts the caret in the input line.
$("panel-output").addEventListener("mouseup", () => {
    if (!termInput.hidden && !getSelection().toString()) { termInput.focus(); placeCaretAtEnd(termInput); }
});
function placeCaretAtEnd(el) {
    const range = document.createRange();
    range.selectNodeContents(el);
    range.collapse(false);
    const sel = getSelection();
    sel.removeAllRanges();
    sel.addRange(range);
}

let currentOut = null;
function createOutput() {
    const pre = $("output");
    const status = $("output-status");
    const panels = $("panel-output").parentElement;
    pre.replaceChildren();
    showEnd("");
    $("output-idle").hidden = true;
    termInput.textContent = "";
    termInput.hidden = true;
    let timer = 0;
    const scroll = () => { panels.scrollTop = panels.scrollHeight; };
    const out = {
        write(text, stream) {
            const last = pre.lastChild;
            if (last && last.dataset.stream === stream) last.textContent += text;
            else {
                const span = document.createElement("span");
                span.dataset.stream = stream;
                if (stream !== "stdout") span.className = stream;
                span.textContent = text;
                pre.append(span);
            }
            if (stream !== "stdin") status.textContent = "";
            scroll();
        },
        running() {
            // Shown only if the program is still running a moment later, so quick runs do not flicker.
            timer = setTimeout(() => setRunState("stop"), 250);
        },
        inputStart(handlers) {
            termHandlers = handlers;
            termInput.hidden = false;
        },
        waiting(focus) {
            clearTimeout(timer);
            setRunState("stop");
            status.textContent = matchMedia("(hover: none)").matches ? "Type a line and press Enter." : "Type a line and press Enter. Ctrl+D ends input, Ctrl+C stops.";
            if (termInput.hidden) return;
            selectTab("output");
            if (focus && document.activeElement !== termInput) { termInput.focus(); placeCaretAtEnd(termInput); }
            scroll();
        },
        noInput() {
            out.write("(input is not available until the page has finished loading; reload to type input)\n", "stderr");
        },
        inputDone() {
            termHandlers = null;
            termInput.hidden = true;
            if (document.activeElement === termInput) termInput.blur();
        },
        done(text, info) {
            clearTimeout(timer);
            setRunState("run");
            showEnd(text, info);
            scroll();
        },
    };
    currentOut = out;
    return out;
}

/** The line under the output; info is shown when it is pointed at or pressed. */
function showEnd(text, info = "") {
    $("output-status").textContent = text;
    $("output-status").classList.toggle("has-info", info !== "");
    $("run-info").textContent = info;
    $("run-info").hidden = true;
}

/** The Run button: "run", "stop" while a program runs, or "loading". */
function setRunState(state) {
    $("btn-run").dataset.state = state;
    $("btn-run").title = state === "stop" ? "Stop (Ctrl+C)" : "Compile and run (Ctrl+Enter)";
    $("run-label").textContent = { run: "Run", stop: "Stop", loading: "Loading…" }[state];
    $("loading").hidden = state !== "loading";
    if (state === "stop") {
        $("view-badge").className = "pg-count live";
        $("view-badge").textContent = "";
    }
    if (state !== "loading" && !lastDiags.some((d) => d.severity === "error")) $("view-badge").hidden = state !== "stop";
}

let hasRun = false;
/** Clears the results of the last run. */
function resetResults() {
    hasRun = false;
    showDiagnostics([]);
    showTab("canvas", false);
    showTab("memory", false);
    createOutput();
    $("output-idle").hidden = false;
}

let toastTimer = 0;
/** Shows a message for a few seconds. */
function toast(text) {
    clearTimeout(toastTimer);
    $("status").textContent = text;
    $("status").hidden = false;
    toastTimer = setTimeout(() => { $("status").hidden = true; }, 5000);
}

/** On a phone, shows the code or the output. */
function setView(view) {
    work.dataset.view = view;
    for (const v of ["code", "output"]) $(`view-${v}`).setAttribute("aria-selected", String(v === view));
}
const kb = (n) => (n < 1024 ? `${n} B` : `${(n / 1024).toFixed(1)} KB`);

// Run: compile, show diagnostics, run, show the result.
let running = false, rerun = false;
async function run({ hot = false } = {}) {
    focusInput = !hot;
    if (running) { rerun = true; stopCurrent(); return; }
    running = true;
    if (!hot) setView("output");
    try {
        await switching;
        do {
            rerun = false;
            await runOnce();
        } while (rerun);
    } finally {
        running = false;
        setRunState("run");
    }
}

async function runOnce() {
    hasRun = true;
    const out = createOutput();
    const res = await compileProject();
    showDiagnostics(res.diags || []);
    if (!res.ok) {
        const errors = lastDiags.filter((d) => d.severity === "error").length;
        if (!lastDiags.length && res.stderr) out.write(res.stderr, "stderr");
        out.done(errors ? `Build failed: ${errors} error${errors === 1 ? "" : "s"}` : "Build failed");
        showTab("canvas", false);
        showTab("memory", false);
        selectTab(lastDiags.length ? "diags" : "output");
        return;
    }
    selectTab("output");
    const r = await runProgram(res.wasm, out);
    const info = [`compile ${Math.round(res.ms)} ms`, r.ms === undefined ? "" : `run ${Math.round(r.ms)} ms`, `out.wasm ${kb(res.wasm.length)}`].filter(Boolean).join("\n");
    const calls = r.calls ?? [], shown = calls.slice(0, CALLS_SHOWN).map((name) => `    in ${name}`);
    if (calls.length > CALLS_SHOWN) shown.push(`    and ${calls.length - CALLS_SHOWN} more`);
    out.done(r.trap ? [`trapped: ${r.trap}`, ...shown].join("\n") : r.stopped ? "stopped" : `exited with code ${r.status}`, info);
    if (r.memory) renderMemoryView($("memory"), { bytes: r.memory, sp: r.sp, stackSize: r.stackSize, debug: r.debug, debugError: r.debugError, stack: r.stack });
}

// Hot reload: recompile and rerun a moment after the last edit.
let hotTimer = 0;
function scheduleHotReload() {
    if (!settings.hot) return;
    clearTimeout(hotTimer);
    hotTimer = setTimeout(() => run({ hot: true }), 400);
}

// Build options: the flags text is what counts; the choices and switches show it and change it.
const isStd = (f) => /^-std=/.test(f);
const hasDebug = (flags) => /^-g(?!0)/.test(flags.filter((f) => /^-g\d?$/.test(f)).pop() || "");
const SWITCHES = {
    "opt-g": { on: hasDebug, mine: (f) => /^-g\d?$/.test(f), flag: "-g" },
    "opt-trapv": { on: (flags) => flags.some(isTrapv), mine: isTrapv, flag: "-ftrapv" },
    "opt-simd": { on: (flags) => flags.filter((f) => /^-m(no-)?simd128$/.test(f)).pop() === "-msimd128", mine: (f) => /^-m(no-)?simd128$/.test(f), flag: "-msimd128" },
};
function isTrapv(f) { return f === "-ftrapv" || f === "-fsanitize=signed-integer-overflow"; }
const C_STANDARDS = ["c99", "c11", "c17"]; // C++ has no choice: wasmcc++ always compiles C++17

function setFlags(flags) {
    settings.flags = flags;
    saveSettings();
    renderOptions();
}
function renderOptions() {
    const flags = projectFlags();
    if ($("flags").value !== settings.flags) $("flags").value = settings.flags;
    for (const [id, s] of Object.entries(SWITCHES)) $(id).checked = s.on(flags);
    $("std-box").hidden = settings.lang === "c++";
    const std = (flags.filter(isStd).pop() || "").replace("-std=", "").replace("gnu", "c");
    $("std").replaceChildren(...C_STANDARDS.map((name) => {
        const label = document.createElement("label"), input = document.createElement("input"), text = document.createElement("span");
        Object.assign(input, { type: "radio", name: "std", value: name, checked: name === std });
        text.textContent = name.toUpperCase();
        label.append(input, text);
        return label;
    }));
}
function initOptions() {
    $("std").addEventListener("change", (e) => {
        setFlags([`-std=${e.target.value}`, ...projectFlags().filter((f) => !isStd(f))].join(" "));
        document.querySelector(`input[name="std"][value="${e.target.value}"]`).focus();
    });
    for (const [id, s] of Object.entries(SWITCHES)) {
        $(id).onchange = (e) => setFlags([...projectFlags().filter((f) => !s.mine(f)), ...(e.target.checked ? [s.flag] : [])].join(" "));
    }
    $("flags").oninput = (e) => setFlags(e.target.value);
    $("btn-reset").onclick = () => setFlags(STARTERS[settings.lang].flags);
}

/** Saves the program as one HTML file that runs on its own. */
async function exportHtml() {
    const res = await compileProject();
    showDiagnostics(res.diags || []);
    if (!res.ok) {
        toast(lastDiags.length ? "Fix the errors first, then export." : res.stderr.trim());
        if (lastDiags.length) { selectTab("diags"); setView("output"); }
        return;
    }
    // wasmcc: exportStandaloneHtml supports these groups of imports.
    const known = new Set(["env", "wasmcc_gfx", "wasmcc_input", "wasmcc_audio", "wasmcc_sys"]);
    const other = WebAssembly.Module.imports(await WebAssembly.compile(res.wasm)).find((i) => !known.has(i.module));
    if (other) { toast(`This program cannot be exported: one HTML file has no support for ${other.module}.`); return; }
    downloadBlob(`${files.fileName()}.html`, exportStandaloneHtml({ title: settings.name, wasmBytes: res.wasm }), "text/html");
}

// Offline use: the service worker caches the page, the compiler and every pack.
async function goOffline() {
    const btn = $("btn-offline");
    if (!("serviceWorker" in navigator)) { toast("This browser cannot save pages for offline use."); return; }
    btn.disabled = true;
    btn.textContent = "Saving…";
    const reg = await navigator.serviceWorker.ready;
    const result = await new Promise((resolve) => {
        const chan = new MessageChannel();
        chan.port1.onmessage = (e) => resolve(e.data);
        reg.active.postMessage({ type: "CACHE_ALL" }, [chan.port2]);
    });
    if (result.ok) {
        settings.offline = true;
        saveSettings();
        btn.textContent = "Saved for offline use";
    } else {
        btn.disabled = false;
        btn.textContent = "Save for offline use";
        toast(`Could not save for offline use: ${result.error}`);
    }
}

// Layout: the output beside or below the editor, the splitter between them, and the file panel.
// In a small window the file panel is a drawer that starts closed, and the window's shape picks the layout unless the user has.
const work = $("work");
const small = matchMedia("(max-width: 900px)"), wideAndShort = matchMedia("(min-width: 560px) and (max-height: 500px)");
let drawerOpen = false;
const isBottom = () => (settings.layout ? settings.layout === "bottom" : small.matches && !wideAndShort.matches);
function applyLayout() {
    const bottom = isBottom(), filesOpen = small.matches ? drawerOpen : settings.filesOpen;
    work.dataset.layout = bottom ? "bottom" : "side";
    work.style.setProperty("--split", `${(settings.split * 100).toFixed(1)}%`);
    $("splitter").setAttribute("aria-orientation", bottom ? "horizontal" : "vertical");
    document.querySelector(`input[name="layout"][value="${bottom ? "bottom" : "side"}"]`).checked = true;
    document.querySelector(".pg-main").dataset.files = filesOpen ? "shown" : "hidden";
    $("btn-files").setAttribute("aria-pressed", String(filesOpen));
}
function toggleFiles() {
    if (small.matches) drawerOpen = !drawerOpen; else settings.filesOpen = !settings.filesOpen;
    applyLayout();
    saveSettings();
}
/** Closes the drawer; the keyboard focus goes back to its button if it was inside. */
function closeDrawer() {
    if (!drawerOpen) return;
    if (document.querySelector(".pg-files").contains(document.activeElement)) $("btn-files").focus();
    drawerOpen = false;
    applyLayout();
}
const setSplit = (f) => { settings.split = Math.min(0.85, Math.max(0.15, f)); applyLayout(); };
function initLayout() {
    const splitter = $("splitter");
    splitter.addEventListener("pointerdown", (e) => {
        e.preventDefault();
        splitter.setPointerCapture(e.pointerId);
        splitter.classList.add("dragging");
        const move = (ev) => {
            const r = work.getBoundingClientRect();
            setSplit(isBottom() ? (r.bottom - ev.clientY) / r.height : (r.right - ev.clientX) / r.width);
        };
        const up = () => {
            splitter.classList.remove("dragging");
            splitter.removeEventListener("pointermove", move);
            saveSettings();
        };
        splitter.addEventListener("pointermove", move);
        splitter.addEventListener("pointerup", up, { once: true });
        splitter.addEventListener("pointercancel", up, { once: true });
    });
    splitter.addEventListener("dblclick", () => { setSplit(0.4); saveSettings(); });
    splitter.addEventListener("keydown", (e) => {
        const grow = { ArrowLeft: 1, ArrowUp: 1, ArrowRight: -1, ArrowDown: -1 }[e.key];
        if (!grow) return;
        e.preventDefault();
        setSplit(settings.split + grow * 0.03);
        saveSettings();
    });
    for (const el of document.querySelectorAll('input[name="layout"]')) el.onchange = () => { settings.layout = el.value === "side" ? "beside" : el.value; applyLayout(); saveSettings(); };
    for (const v of ["code", "output"]) $(`view-${v}`).onclick = () => setView(v);
    $("btn-files").onclick = toggleFiles;
    $("files-backdrop").onclick = closeDrawer;
    // Picking a file leads to the editor.
    document.querySelector(".pg-files").addEventListener("click", (e) => {
        if (e.target.closest(".file > .open")) { closeDrawer(); setView("code"); }
    });
    document.addEventListener("keydown", (e) => { if (e.key === "Escape") closeDrawer(); });
    for (const query of [small, wideAndShort]) query.addEventListener("change", applyLayout);
    applyLayout();
}

// ---------------------------------------------------------------------------------------------
// Start-up.

async function boot() {
    $("btn-run").onclick = () => ($("btn-run").dataset.state === "stop" ? stopCurrent() : run());
    $("btn-offline").onclick = goOffline;
    $("btn-export").onclick = () => exportHtml().catch((err) => toast(`could not export: ${err.message}`));
    $("btn-new-project").onclick = () => { if (!isDirty() || confirm("Replace the files in your project with a new one?")) startProject().catch((err) => toast(`could not start a new project: ${err.message}`)); };
    $("opt-hot").checked = settings.hot;
    $("opt-hot").onchange = (e) => { settings.hot = e.target.checked; saveSettings(); if (settings.hot) run({ hot: true }); };
    for (const el of document.querySelectorAll('input[name="lang"]')) el.onchange = () => useLanguage(el.value);
    for (const menu of document.querySelectorAll(".pg-menu")) menu.addEventListener("click", (e) => { if (e.target.closest("button, a")) menu.hidePopover(); });
    for (const b of document.querySelectorAll("[data-open]")) b.onclick = () => { b.closest("[popover]").hidePopover(); $(b.dataset.open).showPopover(); };
    // The menu under a button opens below it.
    for (const [menu, btn] of [["project-menu", "btn-project"], ["new-menu", "btn-new"]]) {
        $(menu).addEventListener("beforetoggle", () => {
            const at = $(btn).getBoundingClientRect();
            if (at.width) $(menu).style.inset = `${at.bottom + 6}px auto auto ${Math.max(8, at.left)}px`;
        });
    }
    const end = $("output-status"), showInfo = (on) => { $("run-info").hidden = !on || !$("run-info").textContent; };
    end.addEventListener("pointerenter", (e) => { if (e.pointerType === "mouse") showInfo(true); });
    end.addEventListener("pointerleave", (e) => { if (e.pointerType === "mouse") showInfo(false); });
    end.addEventListener("click", (e) => showInfo(e.pointerType === "mouse" || $("run-info").hidden));
    initOptions();
    document.addEventListener("keydown", (e) => {
        // The editor handles Ctrl+Enter itself (and marks the event handled); this covers the rest of the page.
        if (e.key === "Enter" && (e.ctrlKey || e.metaKey) && !e.defaultPrevented) { e.preventDefault(); run(); }
        // Ctrl+B shows or hides the file panel.
        if (e.key.toLowerCase() === "b" && (e.ctrlKey || e.metaKey) && !e.shiftKey && !e.altKey) { e.preventDefault(); $("btn-files").click(); }
    });
    initLayout();
    if (settings.offline) { $("btn-offline").textContent = "Saved for offline use"; $("btn-offline").disabled = true; }

    if (settings.lang) await vfs.init(FOLDERS[settings.lang]);
    else {
        // A first visit, or one from before C++ had its own project: a project with C++ files moves there.
        await vfs.init(FOLDERS.c);
        const old = currentFiles(), lang = projectLanguage(Object.keys(old), projectFlags());
        if (lang === "c++") {
            await vfs.open(FOLDERS["c++"]);
            for (const [path, text] of Object.entries(old)) await vfs.writeFile(path, text);
            // The old copy goes only when the new one is on the disk.
            const copy = new wasmcc_vfs();
            await copy.init(FOLDERS["c++"]);
            if (Object.entries(old).every(([path, text]) => copy.readFile(path) === text)) {
                await vfs.open(FOLDERS.c);
                await vfs.clear();
                await vfs.open(FOLDERS["c++"]);
            }
        }
        const fresh = newProject(lang);
        for (const k of Object.keys(fresh)) settings[k] ??= fresh[k];
        settings.lang = lang;
    }
    if (vfs.listFiles().length === 0) await startProject(); else files.reopen();
    renderProject();
    saveSettings();
    if (vfs.backend !== "opfs") toast("This browser does not keep files. Download your project before you leave.");

    if ("serviceWorker" in navigator) {
        navigator.serviceWorker.register("sw.js").catch((err) => console.warn("service worker:", err));
    }
    try {
        await loadCompiler(currentLanguage());
    } catch (err) {
        toast(`The compiler failed to load: ${err.message}`);
    }
    document.documentElement.dataset.ready = "1";
}

boot();
