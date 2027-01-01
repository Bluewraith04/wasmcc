// Platform tests: the Rust bindings, the playground's modules in Node, and the built site (docs and
// playground) in Chromium, served under a sub-path the way GitHub Pages serves a project site.
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { wasmcc_vfs } from "../../platform/playground/vfs.mjs";
import { hexDump } from "../../platform/playground/memview.mjs";
import { EXAMPLES } from "./sample_programs.mjs";
import { createZip, readZip } from "../../platform/playground/zip.mjs";
import { wasmccCreateCompiler } from "../../platform/embed/wasmcc_embed.mjs";
import { wasmccCreateHost, runMain, startFrameLoop } from "../../platform/host_abi/wasmcc_host.mjs";
import { isCppSource, isSource } from "../../platform/playground/languages.mjs";
import { buildSite } from "../../scripts/build_site.mjs";
import { startSiteServer } from "../../scripts/serve_site.mjs";

const ROOT = process.cwd();
const PLAYWRIGHT_ENTRY = path.join(ROOT, "tests", "platform", "browser_deps", "node_modules", "playwright", "index.mjs");
const BASE = "/wasmcc/";

function fail(msg) {
    console.error("FAIL [platform]:", msg);
    process.exit(1);
}

/** Every relative href and src in the site's HTML must point at a file in the site. */
function checkSiteLinks(siteDir) {
    let checked = 0;
    for (const file of fs.readdirSync(siteDir, { recursive: true })) {
        if (!String(file).endsWith(".html")) continue;
        const html = fs.readFileSync(path.join(siteDir, file), "utf8");
        const ids = new Set([...html.matchAll(/\sid="([^"]+)"/g)].map((m) => m[1]));
        for (const m of html.matchAll(/\s(?:href|src)="([^"]+)"/g)) {
            const ref = m[1];
            if (/^(https?:|mailto:|data:|blob:)/.test(ref)) continue;
            if (ref.startsWith("/")) fail(`${file}: absolute URL ${ref} breaks under a sub-path`);
            const [target, hash] = ref.split("#");
            let p = target ? path.join(siteDir, path.dirname(String(file)), target) : path.join(siteDir, String(file));
            if (fs.existsSync(p) && fs.statSync(p).isDirectory()) p = path.join(p, "index.html");
            if (!fs.existsSync(p)) fail(`${file}: broken link ${ref}`);
            if (hash && p.endsWith(".html")) {
                const targetIds = target ? new Set([...fs.readFileSync(p, "utf8").matchAll(/\sid="([^"]+)"/g)].map((x) => x[1])) : ids;
                if (!targetIds.has(hash)) fail(`${file}: link ${ref} has no #${hash} target`);
            }
            checked++;
        }
    }
    return checked;
}

export async function runPlatformTests() {
    // 1. Rust host ABI bindings
    const cargoTest = spawnSync("cargo", ["test", "--manifest-path", path.join(ROOT, "platform", "bindings", "Cargo.toml")], {
        encoding: "utf8",
    });
    if (cargoTest.status !== 0) fail(`cargo test failed:\n${cargoTest.stderr || cargoTest.stdout}`);
    console.log("  [platform] Rust bindings cargo test: PASSED");

    // 2. The playground's project files and compile arguments, in Node
    const vfs = new wasmcc_vfs({ preferOpfs: false });
    await vfs.init();
    await vfs.writeFile("util.h", "static inline int mul2(int x) { return x * 2; }\n");
    await vfs.writeFile("main.c", '#include "util.h"\nint helper(void);\nint main(void) { return mul2(helper()); }\n');
    await vfs.writeFile("helper.c", "int helper(void) { return 21; }\n");
    const compiler = await wasmccCreateCompiler({
        wasmUrl: pathToFileURL(path.join(ROOT, "build", "dist", "wasmcc.wasm")).href,
        manifestUrl: pathToFileURL(path.join(ROOT, "build", "dist", "packs", "manifest.json")).href,
    });
    const sources = vfs.listFiles().filter((f) => f.endsWith(".c")).map((f) => `/project/${f}`);
    const cRes = await compiler.compile({ files: vfs.toVirtualFilesMap("/project"), args: ["-I", "/project", ...sources, "-o", "/out.wasm"] });
    if (!cRes.ok) fail(`multi-file compile failed:\n${cRes.stderr}`);
    const host = wasmccCreateHost();
    const inst = (await WebAssembly.instantiate(cRes.wasm, host.importObject)).instance;
    host.bindMemory(inst.exports.memory);
    if (runMain(inst) !== 42) fail("multi-file program did not return 42");
    await vfs.clear();
    if (vfs.listFiles().length !== 0) fail("vfs.clear() left files behind");
    const dump = hexDump(new Uint8Array([72, 105, 0, 255]), 0, 1);
    if (!dump.includes("48 <span class=\"sp\">69</span> 00 ff") || !dump.includes("Hi..")) fail(`hexDump output unexpected:\n${dump}`);
    console.log("  [platform] project files, multi-file compile, memory view: PASSED");

    // A program that is nested too deeply ends with a clear error, and the compiler still works afterwards
    const deep = `int main(void) { return ${"(".repeat(200000)}1${")".repeat(200000)}; }\n`;
    const crash = await compiler.compile({ files: { "/deep.c": deep }, args: ["/deep.c", "-o", "/deep.wasm"] }).then(() => "no error", (e) => e.message);
    if (crash !== "the compiler ran out of stack space: the program is nested too deeply") fail(`deeply nested program: ${crash}`);
    const after = await compiler.compile({ files: { "/a.c": "int main(void) { return 0; }\n" }, args: ["/a.c", "-o", "/a.wasm"] });
    if (!after.ok) fail(`the compiler does not work after a crash:\n${after.stderr}`);
    console.log("  [platform] deeply nested program: PASSED");

    // A program that needs more memory than a page can have does so too
    const big = "char a[4294000000u] = { 1 };\nint main(void) { return a[0]; }\n";
    const full = await compiler.compile({ files: { "/big.c": big }, args: ["/big.c", "-o", "/big.wasm"] }).then(() => "no error", (e) => e.message);
    if (full !== "there is not enough memory to compile this program") fail(`program that is too big: ${full}`);
    const next = await compiler.compile({ files: { "/a.c": "int main(void) { return 0; }\n" }, args: ["/a.c", "-o", "/a.wasm"] });
    if (!next.ok) fail(`the compiler does not work after memory was out:\n${next.stderr}`);
    console.log("  [platform] program that needs too much memory: PASSED");

    // 3. Frame callbacks: sys_on_frame + startFrameLoop, stopping by NULL and by exit()
    const frameSrc = (end) => `#include <stdio.h>\n#include <stdlib.h>\n#include <wasm_sys.h>\nstatic int n;\n` +
        `static void frame(double ms) { (void)ms; printf("frame %d\\n", ++n); if (n == 3) { ${end} } }\n` +
        `int main(void) { sys_on_frame(frame); return 0; }\n`;
    for (const [end, want] of [["sys_on_frame(NULL);", 0], ["exit(7);", 7]]) {
        const r = await compiler.compile({ files: { "/f.c": frameSrc(end) }, args: ["/f.c", "-o", "/f.wasm"] });
        if (!r.ok) fail(`frame program failed to compile:\n${r.stderr}`);
        let out = "";
        const h = wasmccCreateHost({ onStdout: (t) => { out += t; } });
        const i = (await WebAssembly.instantiate(r.wasm, h.importObject)).instance;
        h.bindMemory(i.exports.memory);
        runMain(i, h);
        const res = await startFrameLoop(i, h, { requestFrame: (f) => setTimeout(f, 0) }).done;
        if (res.status !== want || !out.includes("frame 3") || out.includes("frame 4")) {
            fail(`frame loop (${end}) gave status ${res.status}, output ${JSON.stringify(out)}`);
        }
    }
    console.log("  [platform] frame loop (sys_on_frame, startFrameLoop): PASSED");

    // 4. Every example compiles
    const cppCompiler = await wasmccCreateCompiler({
        language: "c++",
        wasmUrl: pathToFileURL(path.join(ROOT, "build", "dist", "wasmcc++.wasm")).href,
        manifestUrl: pathToFileURL(path.join(ROOT, "build", "dist", "packs", "manifest.json")).href,
    });
    // Global C++ objects live until the frame loop ends: by NULL, exit(), the page's stop(), or stop() inside a frame
    const loopSrc = (end) => `#include <cstdio>\n#include <cstdlib>\n#include <vector>\n#include <wasm_sys.h>\n` +
        `std::vector<int> seen;\nstruct Noise { ~Noise() { std::printf("gone %d", (int)seen.size()); } } noise;\n` +
        `void frame(double) { seen.push_back(1); std::printf("frame %d\\n", (int)seen.size()); if (seen.size() == 3) { ${end} } }\n` +
        `int main() { seen = {0}; sys_on_frame(frame); return 5; }\n`;
    for (const [end, stopAt, want] of [["sys_on_frame(nullptr);", "", { status: 0 }], ["std::exit(7);", "", { status: 7 }],
        ["", "between", { status: 0, stopped: true }], ["", "inside", { status: 0, stopped: true }]]) {
        const r = await cppCompiler.compile({ files: { "/f.cpp": loopSrc(end) }, args: ["/f.cpp", "-o", "/f.wasm"] });
        if (!r.ok) fail(`C++ frame program failed to compile:\n${r.stderr}`);
        let out = "", loop = null, frames = 0;
        const h = wasmccCreateHost({ onStdout: (t) => { out += t; if (stopAt === "inside" && out.endsWith("frame 3\n")) loop.stop(); } });
        const i = (await WebAssembly.instantiate(r.wasm, h.importObject)).instance;
        h.bindMemory(i.exports.memory);
        const rc = runMain(i, h);
        loop = startFrameLoop(i, h, {
            requestFrame: (f) => setTimeout(f, 0),
            beforeFrame: () => { frames++; },
            afterFrame: () => { if (stopAt === "between" && frames === 2) setTimeout(() => loop.stop(), 0); },
        });
        const res = await loop.done;
        if (rc !== 5 || JSON.stringify(res) !== JSON.stringify(want) || out !== "frame 2\nframe 3\ngone 3") {
            fail(`C++ frame loop (${end || stopAt}) gave ${rc} ${JSON.stringify(res)}, output ${JSON.stringify(out)}`);
        }
    }
    console.log("  [platform] C++ objects live until the frame loop ends: PASSED");

    for (const ex of EXAMPLES) {
        const files = {};
        for (const [k, v] of Object.entries(ex.files)) files[`/project/${k}`] = v;
        for (const k of Object.keys(ex.fetch || {})) files[`/project/${k}`] = fs.readFileSync(path.join(ROOT, "tests", "fixtures", k), "utf8");
        const sources = Object.keys(files).filter(isSource);
        const r = await (sources.some(isCppSource) ? cppCompiler : compiler).compile({ files, args: [...ex.flags.split(" "), "-I", "/project", ...sources, "-o", "/out.wasm"] });
        if (!r.ok) fail(`sample "${ex.title}" does not compile:\n${r.stderr}`);
    }
    console.log(`  [platform] ${EXAMPLES.length} sample programs compile: PASSED`);

    // 5. The site: built, every link resolves, no absolute URLs
    const { out: siteDir, pages } = buildSite();
    const links = checkSiteLinks(siteDir);
    console.log(`  [platform] site: ${pages.length} pages, ${links} links resolve: PASSED`);

    // 6. In Chromium, under a sub-path
    if (!fs.existsSync(PLAYWRIGHT_ENTRY)) fail("Playwright not installed in tests/platform/browser_deps");
    const { chromium } = await import(pathToFileURL(PLAYWRIGHT_ENTRY).href);
    const { server, url } = await startSiteServer({ base: BASE });
    const browser = await chromium.launch({ headless: true });
    try {
        await checkDocsExamples(browser, url, compiler, cppCompiler);
        await checkPlaygroundSound(browser, url);
        const context = await browser.newContext({ acceptDownloads: true, colorScheme: "light" });
        const page = await context.newPage();
        const pageErrors = [];
        page.on("pageerror", (e) => pageErrors.push(String(e)));
        // Every request of the page and its workers, to see when the C++ compiler is loaded.
        const requests = [];
        const pageRequests = []; // without the requests the service worker makes to answer them
        context.on("request", (q) => { requests.push(q.url()); if (!q.serviceWorker()) pageRequests.push(q.url()); });
        const cppLoads = (list = requests) => list.filter((u) => /wasmcc\+\+\.wasm|stl-rt\.pack\.json/.test(u));
        // Prompts take answers from promptAnswers (first in, first out); other dialogs are accepted.
        const promptAnswers = [];
        page.on("dialog", (d) => (d.type() === "prompt" && promptAnswers.length ? d.accept(promptAnswers.shift()) : d.accept()));
        // Replaces the open file's text in CodeMirror.
        const setSource = async (text) => {
            await page.click("#editor .cm-content");
            await page.keyboard.press("ControlOrMeta+A");
            await page.keyboard.insertText(text);
        };

        // Docs: the overview page, the theme toggle, a section page.
        await page.goto(url, { waitUntil: "networkidle" });
        if (!(await page.textContent(".hero h1")).includes("wasmcc")) fail("docs index has no hero");
        // The site ships its fonts; both must load from assets/fonts.
        const fontsLoaded = () => page.evaluate(async () => { await document.fonts.ready; return [...document.fonts].filter((f) => f.status === "loaded").map((f) => f.family.replace(/"/g, "")); });
        const docFonts = await fontsLoaded();
        if (!docFonts.includes("Inter") || !docFonts.includes("JetBrains Mono")) fail(`docs fonts not loaded: ${docFonts}`);
        await page.click("[data-theme-toggle]");
        if ((await page.getAttribute("html", "data-theme")) !== "dark") fail("theme toggle did not switch to dark");
        for (const [title, file, text] of [["API reference", "api-reference", "wasmccCreateCompiler"], ["Limitations", "limitations", "Exceptions are not supported"]]) {
            await page.click(`nav[aria-label=Documentation] >> text=${title}`);
            await page.waitForURL(new RegExp(`/${file}\\.html$`));
            if ((await page.textContent("h1.page-title")) !== title) fail(`the title of ${file}.html is missing`);
            if (!(await page.textContent(".content")).includes(text)) fail(`${file}.html does not mention "${text}"`);
        }
        console.log("  [platform] docs pages and theme toggle (Chromium): PASSED");

        // Playground: the theme carries over; the hello example runs.
        await page.click(".site-nav >> text=Playground");
        await page.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 20000 });
        if ((await page.getAttribute("html", "data-theme")) !== "dark") fail("theme did not carry over to the playground");
        const pgFonts = await fontsLoaded();
        if (!pgFonts.includes("Inter") || !pgFonts.includes("JetBrains Mono")) fail(`playground fonts not loaded: ${pgFonts}`);
        const status = () => page.textContent("#output-status");
        const runAndWait = async (re = /exited|failed|trapped|stopped/) => {
            await page.click("#btn-run");
            await page.waitForFunction((src) => new RegExp(src).test(document.getElementById("output-status").textContent), re.source, { timeout: 30000 });
            return { out: await page.textContent("#output"), status: await status() };
        };
        const setFlags = (flags) => setBuildFlags(page, flags);
        const example = (title) => loadSample(page, title);
        if (/example/i.test(await page.textContent("body"))) fail("the playground still offers examples");
        if (await page.isVisible(".pg-files")) fail("the file panel starts open");
        let r = await runAndWait();
        if (!r.out.includes("hello, world") || r.status !== "exited with code 0") fail(`hello: ${JSON.stringify(r)}`);
        if (await page.isVisible(".pg-tabs")) fail("the result tabs show with only the output");
        await page.hover("#output-status");
        if (!(await page.isVisible("#run-info")) || !/compile \d+ ms\nrun \d+ ms\nout\.wasm \d/.test(await page.textContent("#run-info"))) fail(`run details: ${await page.textContent("#run-info")}`);

        // Interactive input: the program waits, the user types into the terminal, output continues.
        // The service worker answers the program's requests for input, so wait until it controls the page.
        await page.waitForFunction(() => navigator.serviceWorker.controller !== null, null, { timeout: 30000 });
        const waitForInput = () => page.waitForFunction(() => /Type a line/.test(document.getElementById("output-status").textContent), null, { timeout: 15000 });
        await example("Reading input");
        await page.click("#btn-run");
        await waitForInput();
        if (!(await page.textContent("#output")).includes("What is your name? ")) fail("the prompt was not shown before input");
        if ((await page.evaluate(() => document.activeElement?.id)) !== "term-input") fail("the terminal did not take focus");
        await page.keyboard.type("Ada");
        await page.keyboard.press("Enter");
        await page.waitForFunction(() => document.getElementById("output").textContent.includes("Two numbers: "));
        await waitForInput();
        await page.keyboard.type("3 4");
        await page.keyboard.press("Enter");
        await page.waitForFunction(() => /exited/.test(document.getElementById("output-status").textContent), null, { timeout: 15000 });
        r = { out: await page.textContent("#output"), status: await status() };
        if (!r.out.includes("What is your name? Ada\nHello, Ada.") || !r.out.includes("Two numbers: 3 4\n3 + 4 = 7")) fail(`stdin example: ${JSON.stringify(r)}`);
        if (!(await page.isHidden("#term-input"))) fail("the input line is still shown after the program ended");

        // Ctrl+D ends input; Ctrl+C stops a program that waits for input.
        await setSource('#include <stdio.h>\nint main(void) {\n    int c, n = 0;\n    while ((c = getchar()) != EOF) n++;\n    printf("read %d bytes\\n", n);\n    return 0;\n}\n');
        await page.click("#btn-run");
        await waitForInput();
        await page.keyboard.type("abc");
        await page.keyboard.press("Enter");
        await waitForInput();
        await page.keyboard.press("Control+D");
        await page.waitForFunction(() => /exited/.test(document.getElementById("output-status").textContent), null, { timeout: 15000 });
        if (!(await page.textContent("#output")).includes("read 4 bytes")) fail(`Ctrl+D: ${await page.textContent("#output")}`);
        await page.click("#btn-run");
        await waitForInput();
        await page.keyboard.press("Control+C");
        await page.waitForFunction(() => document.getElementById("output-status").textContent === "stopped", null, { timeout: 15000 });
        console.log("  [platform] interactive input: prompt, typing, Ctrl+D, Ctrl+C: PASSED");

        await example("Structs and pointers");
        r = await runAndWait();
        if (!r.out.includes("1 -> 4 -> 9 -> 16 -> 25")) fail(`structs example: ${JSON.stringify(r)}`);

        await example("A SIMD loop");
        r = await runAndWait();
        if (!r.out.includes("out[10] = 11.0")) fail(`SIMD example: ${JSON.stringify(r)}`);

        await example("Decode an image (stb_image)");
        r = await runAndWait();
        if (!r.out.includes("decoded 16 x 12")) fail(`stb_image example: ${JSON.stringify(r)}`);
        if (await page.isHidden("#tab-canvas")) fail("stb_image example did not show the Canvas tab");

        // The bouncing ball keeps running until Stop; its canvas has drawn pixels.
        await example("Bouncing ball");
        await page.click("#btn-run");
        await page.waitForSelector("#btn-run[data-state=stop]", { timeout: 15000 });
        // The worker owns the canvas, so the page cannot read it; decode a screenshot instead.
        await page.waitForTimeout(300);
        const shot = (await page.locator("#canvas").screenshot()).toString("base64");
        const drawn = await page.evaluate(async (b64) => {
            const img = new Image();
            img.src = `data:image/png;base64,${b64}`;
            await img.decode();
            const c = new OffscreenCanvas(img.width, img.height);
            const g = c.getContext("2d");
            g.drawImage(img, 0, 0);
            const d = g.getImageData(0, 0, img.width, img.height).data;
            let dark = 0, light = 0;
            for (let i = 0; i < d.length; i += 4) {
                if (d[i] < 50) dark++;
                else if (d[i] > 240) light++;
            }
            return { w: img.width, h: img.height, dark, light };
        }, shot);
        if (drawn.dark < 100 || drawn.light < drawn.w * drawn.h / 2) fail(`bouncing ball canvas: ${JSON.stringify(drawn)}`);
        await page.click("#btn-run");
        await page.waitForFunction(() => document.getElementById("output-status").textContent === "stopped");

        // A drawing program that never returns from main runs in the worker too, so Stop ends it.
        await setSource("#include <wasm_gfx.h>\nint main(void) {\n    gfx_init(64, 64);\n    for (;;) {}\n}\n");
        await page.click("#btn-run");
        await page.waitForSelector("#btn-run[data-state=stop]", { timeout: 15000 });
        await page.waitForTimeout(200);
        await page.click("#btn-run");
        await page.waitForFunction(() => document.getElementById("output-status").textContent === "stopped");

        // The WebGPU example either draws or reports that WebGPU is missing (headless CI has no GPU).
        await example("A WebGPU triangle");
        await page.click("#btn-run");
        await page.waitForFunction(() => /WebGPU device ready|not available/.test(document.getElementById("output").textContent), null, { timeout: 20000 });
        if (await page.isVisible("#btn-run[data-state=stop]")) await page.click("#btn-run");
        console.log("  [platform] programs: hello, stdin, structs, SIMD, stb_image, frame loop, WebGPU: PASSED");

        // A compile error shows in Diagnostics and in the editor gutter.
        await example("Hello world");
        await setSource("int main(void) {\n    return 0\n}\n");
        r = await runAndWait();
        if (!r.status.startsWith("Build failed")) fail(`syntax error not reported: ${JSON.stringify(r)}`);
        if (!/^[1-9]/.test(await page.textContent("#diags-count"))) fail("Diagnostics tab count did not update");
        if ((await page.locator("#editor .cm-lint-marker-error").count()) < 1) fail("no error marker in the editor gutter");
        await page.click("#diags button");

        // The fix it suggests can be applied: the program then compiles, and the Diagnostics tab goes.
        await page.click("#diags >> text=Apply fix");
        await page.waitForFunction(() => /exited with code 0/.test(document.getElementById("output-status").textContent), null, { timeout: 15000 });
        if (!(await page.textContent("#editor .cm-content")).includes("return 0;")) fail("Apply fix did not insert the semicolon");
        if (await page.isVisible("#tab-diags")) fail("the Diagnostics tab shows without diagnostics");

        // A program that never ends runs in a worker and can be stopped.
        await setSource("int main(void) {\n    for (;;) {}\n}\n");
        await page.click("#btn-run");
        await page.waitForSelector("#btn-run[data-state=stop]", { timeout: 15000 });
        await page.click("#btn-run");
        await page.waitForFunction(() => document.getElementById("output-status").textContent === "stopped");

        // -g shows the Memory tab.
        await setSource('#include <stdio.h>\nint main(void) {\n    puts("mem");\n    return 3;\n}\n');
        await setFlags("-std=c17 -g");
        r = await runAndWait();
        if (r.status !== "exited with code 3") fail(`-g run: ${JSON.stringify(r)}`);
        if (await page.isHidden("#tab-memory")) fail("-g did not show the Memory tab");
        await page.click("#tab-memory");
        if (!(await page.textContent("#memory")).includes("stack 64 KB")) fail("Memory tab has no stack size");

        // After a trap it shows the variables of the running functions, and an address leads to the bytes.
        await setSource('int total = 41;\nstatic int inner(int *p) {\n    int copy = *p;\n    int *at = &copy;\n    __builtin_trap();\n    return *at;\n}\nint main(void) {\n    int outer = 7;\n    total++;\n    return inner(&outer) + total;\n}\n');
        r = await runAndWait();
        if (!r.status.includes("trapped") || !/in inner\s+in main/.test(r.status)) fail(`trap status: ${JSON.stringify(r)}`);
        await page.click("#tab-memory");
        const vars = (await page.textContent("#memory .pg-vars")).replace(/\s+/g, " ");
        if (!/In inner ?copy int 7 0x\w+ ?In main ?outer int 7 0x\w+ ?Global and static variables ?total int 42 0x/.test(vars)) fail(`Memory tab variables: ${vars}`);
        await page.click("#memory .pg-vars .at >> nth=-1");
        if (!/2a 00 00 00/.test(await page.textContent("#memory .pg-hex"))) fail("an address in the Memory tab does not show its bytes");
        console.log("  [platform] diagnostics, Stop for endless loops, -g memory view: PASSED");

        // The project as a mini IDE: folders, several modules, tabs, new/rename/delete, zip out and in.
        await setFlags("-std=c17");
        await example("Modules and folders");
        r = await runAndWait();
        if (!r.out.includes("perimeter 20.0, longest side 5.0")) fail(`modules example: ${JSON.stringify(r)}`);
        await page.click("#btn-files");
        const treeText = await page.textContent("#file-list");
        for (const name of ["geom", "util", "vec.c", "stats.h", "main.c"]) if (!treeText.includes(name)) fail(`file tree lacks ${name}: ${treeText}`);
        // Syntax highlighting: keywords and strings get CodeMirror's highlight classes.
        if ((await page.locator("#editor .cm-line span").count()) < 10) fail("the editor shows no highlighted tokens");

        // An error in a file inside a folder: listed with its path, marked in the tree, opened on click.
        await page.click('#file-list button[title="geom/vec.c"]');
        await setSource('#include "vec.h"\ndouble vec2_dist(vec2 a, vec2 b) { return a.x - b.x + undefined_name; }\n');
        r = await runAndWait();
        if (!r.status.startsWith("Build failed")) fail(`error in geom/vec.c not reported: ${JSON.stringify(r)}`);
        if (!(await page.textContent("#diags")).includes("geom/vec.c:2:")) fail(`diagnostic lacks the folder path: ${await page.textContent("#diags")}`);
        if ((await page.locator('#file-list button[title="geom/vec.c"][data-problem="error"]').count()) !== 1) fail("geom/vec.c is not marked in the tree");
        await page.click('#editor-tabs button[title="main.c"]');
        await page.click("#diags button");
        if ((await page.getAttribute("#editor-tabs .pg-etab.active button", "title")) !== "geom/vec.c") fail("clicking a diagnostic did not open its file");
        await setSource('#include <math.h>\n#include "vec.h"\ndouble vec2_dist(vec2 a, vec2 b) { return hypot(a.x - b.x, a.y - b.y); }\n');

        // New file in a folder (a prompt), then rename it, then delete it.
        promptAnswers.push("util/extra.c");
        await page.click("#btn-new");
        await page.click("#btn-new-file");
        await page.waitForSelector('#editor-tabs button[title="util/extra.c"]');
        await setSource('int extra(void) { return 7; }\n');
        promptAnswers.push("util/more.c");
        await page.locator('#file-list .item:has(button[title="util/extra.c"]) .act').click();
        await page.click("#row-menu >> text=Rename or move");
        await page.waitForSelector('#file-list button[title="util/more.c"]');
        if ((await page.locator('#editor-tabs button[title="util/more.c"]').count()) !== 1) fail("renaming did not update the tab");
        r = await runAndWait();
        if (!r.out.includes("perimeter 20.0")) fail(`modules example after edits: ${JSON.stringify(r)}`);

        // Download the project as a .zip and check its contents.
        const [zipDownload] = await Promise.all([page.waitForEvent("download"), openMenu(page, "#btn-project", "#btn-download")]);
        const zipPath = path.join(ROOT, "build", "test_out", "project.zip");
        fs.mkdirSync(path.dirname(zipPath), { recursive: true });
        await zipDownload.saveAs(zipPath);
        const zipped = await readZip(fs.readFileSync(zipPath));
        for (const name of ["main.c", "geom/vec.c", "geom/vec.h", "util/stats.c", "util/more.c"]) if (!zipped[name]) fail(`downloaded zip lacks ${name}: ${Object.keys(zipped)}`);
        if (!new TextDecoder().decode(zipped["util/more.c"]).includes("return 7")) fail("downloaded zip has stale file contents");

        await page.locator('#file-list .item:has(button[title="util/more.c"]) .act').click();
        await page.click("#row-menu >> text=Delete");
        await page.waitForFunction(() => !document.querySelector('#file-list button[title="util/more.c"]'));

        // Import a .zip project (with a top-level folder, as zipping a folder makes): it replaces the project.
        const importZip = path.join(ROOT, "build", "test_out", "import.zip");
        fs.writeFileSync(importZip, await createZip({
            "demo/main.c": '#include <stdio.h>\n#include "lib/answer.h"\nint main(void) { printf("imported %d\\n", answer()); return 0; }\n',
            "demo/lib/answer.h": "int answer(void);\n",
            "demo/lib/answer.c": '#include "answer.h"\nint answer(void) { return 42; }\n',
        }));
        await page.setInputFiles("#import-input", importZip);
        await page.waitForSelector('#file-list button[title="lib/answer.c"]');
        r = await runAndWait();
        if (!r.out.includes("imported 42")) fail(`imported zip project: ${JSON.stringify(r)}`);

        // Import single files: they are added to the project.
        await page.setInputFiles("#import-input", { name: "notes.txt", mimeType: "text/plain", buffer: Buffer.from("hello notes\n") });
        await page.waitForSelector('#file-list button[title="notes.txt"]');
        await page.locator("#editor-tabs .pg-etab.active .close").click();
        if ((await page.locator('#editor-tabs button[title="notes.txt"]').count()) !== 0) fail("closing a tab did not remove it");
        console.log("  [platform] IDE: folders, modules, tabs, new/rename/delete, zip download and import: PASSED");

        // C++: nothing of the C++ compiler was loaded for the C projects; the first C++ project loads it, once.
        if (cppLoads().length) fail(`the C++ compiler was loaded for C projects: ${cppLoads()}`);
        for (const [title, text] of [["C++ classes", "total area 27.57"], ["C++ containers", "the 3"], ["C++ templates", "largest: pear"]]) {
            await example(title);
            r = await runAndWait();
            if (!r.out.includes(text) || r.status !== "exited with code 0") fail(`example "${title}": ${JSON.stringify(r)}`);
        }
        const loads = cppLoads(pageRequests);
        if (loads.filter((u) => u.endsWith("wasmcc++.wasm")).length !== 1 || loads.length !== 2) fail(`loads of the C++ compiler: ${loads}`);
        // Names of the C++ library and keywords are coloured, and an error in a .cpp file is marked.
        const keyword = await page.evaluate(() => [...document.querySelectorAll("#editor .cm-line span")].some((s) => s.textContent === "template"));
        if (!keyword) fail("the editor does not colour C++ keywords");
        await setSource("#include <iostream>\nint main() {\n    std::cout << missing;\n}\n");
        r = await runAndWait();
        if (!r.status.startsWith("Build failed: 1 error") || !(await page.textContent("#diags")).includes("main.cpp:3:18")) fail(`error in a .cpp file: ${JSON.stringify(r)}`);
        // A project of C and C++ files: new files start with fitting text, and all of them are linked.
        promptAnswers.push("part.cpp");
        await page.click("#btn-new");
        await page.click("#btn-new-file");
        await page.waitForSelector('#editor-tabs button[title="part.cpp"]');
        if (!(await page.textContent("#editor .cm-content")).includes("#include <iostream>")) fail("a new .cpp file has no starting text");
        await setSource('#include <iostream>\n#include <string>\nextern "C" int twice(int);\nvoid part() {\n    std::string name;\n    std::cin >> name;\n    std::cout << name << " " << twice(21) << "\\n";\n}\n');
        promptAnswers.push("util/twice.c");
        await page.click("#btn-new");
        await page.click("#btn-new-file");
        await page.waitForSelector('#editor-tabs button[title="util/twice.c"]');
        await setSource("int twice(int class) { return class * 2; }\n");
        await page.click('#file-list button[title="main.cpp"]');
        await setSource("void part();\nint main() { part(); return 4; }\n");
        await page.click("#btn-run");
        await waitForInput();
        await page.keyboard.type("Ada");
        await page.keyboard.press("Enter");
        await page.waitForFunction(() => /exited/.test(document.getElementById("output-status").textContent), null, { timeout: 15000 });
        r = { out: await page.textContent("#output"), status: await status() };
        if (!r.out.includes("Ada 42") || r.status !== "exited with code 4") fail(`C and C++ project: ${JSON.stringify(r)}`);
        // A program that overflows the compiler's stack gives an error, and the next one compiles.
        await setSource(`int main() { return ${"(".repeat(200000)}1${")".repeat(200000)}; }\n`);
        r = await runAndWait();
        if (!r.status.startsWith("Build failed") || !r.out.includes("nested too deeply")) fail(`deeply nested program: ${JSON.stringify(r).slice(0, 500)}`);
        await example("C++ classes");
        r = await runAndWait();
        if (!r.out.includes("total area 27.57")) fail(`C++ after a crash: ${JSON.stringify(r)}`);
        await example("Hello world");
        r = await runAndWait();
        if (!r.out.includes("hello, world")) fail(`C after C++: ${JSON.stringify(r)}`);
        console.log("  [platform] C++ programs, compiler loaded on demand, C and C++ project: PASSED");

        // Build options: the choices edit the flags, and the flags set the choices.
        await setFlags("-std=c11 -msimd128 -DX=1");
        await page.click("#btn-options");
        const flags = () => page.inputValue("#flags");
        if (!(await page.isChecked("#opt-simd")) || await page.isChecked("#opt-g") || !(await page.isChecked('input[name="std"][value="c11"]'))) fail("the build options do not follow the flags");
        await page.check("#opt-g");
        await page.check("#opt-trapv");
        await page.uncheck("#opt-simd");
        await page.check('input[name="std"][value="c99"]');
        if ((await flags()) !== "-std=c99 -DX=1 -g -ftrapv") fail(`the build options gave ${await flags()}`);
        await page.click("#btn-reset");
        if ((await flags()) !== "-std=c17") fail(`reset gave ${await flags()}`);
        await page.keyboard.press("Escape");

        // C and C++ have a project each: switching keeps both, also over a reload.
        await setSource('#include <stdio.h>\nint main(void) { puts("my C"); return 0; }\n');
        await page.check('input[name="lang"][value="c++"]');
        await page.waitForFunction(() => document.querySelector('#editor-tabs button[title="shapes.hpp"], #editor-tabs button[title="main.cpp"]'));
        await openMenu(page, "#btn-project", "#btn-new-project");
        await page.waitForFunction(() => document.querySelector("#editor .cm-content").textContent.includes("hello, world"));
        await page.click("#btn-options");
        if (await page.isVisible("#std")) fail("C++ offers a choice of standard, but the compiler has only C++17");
        await page.keyboard.press("Escape");
        await setSource('#include <iostream>\nint main() { std::cout << "my C++\\n"; }\n');
        await page.check('input[name="lang"][value="c"]');
        await page.waitForFunction(() => document.querySelector("#editor .cm-content").textContent.includes("my C"));
        r = await runAndWait();
        if (r.out !== "my C\n") fail(`the C project after switching: ${JSON.stringify(r)}`);
        await page.check('input[name="lang"][value="c++"]');
        await page.waitForSelector('#editor-tabs button[title="main.cpp"]');
        await page.reload();
        await page.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 30000 });
        r = await runAndWait();
        if (r.out !== "my C++\n") fail(`the C++ project after a reload: ${JSON.stringify(r)}`);
        await page.check('input[name="lang"][value="c"]');
        await page.waitForSelector('#editor-tabs button[title="main.c"]');

        // Export as HTML: the file runs on its own.
        const [htmlDownload] = await Promise.all([page.waitForEvent("download"), openMenu(page, "#btn-project", "#btn-export")]);
        const htmlPath = path.join(ROOT, "build", "test_out", "export.html");
        await htmlDownload.saveAs(htmlPath);
        const alone = await context.newPage();
        await alone.goto(pathToFileURL(htmlPath).href);
        await alone.waitForFunction(() => document.body.innerText.includes("my C"), null, { timeout: 15000 });
        await alone.close();
        console.log("  [platform] build options, separate C and C++ projects, HTML export: PASSED");

        // A project from before C++ had its own folder moves there whole.
        const older = await browser.newContext();
        const oldPage = await older.newPage();
        await oldPage.goto(url);
        await oldPage.evaluate(async () => {
            localStorage.setItem("wasmcc-playground", JSON.stringify({ flags: "-std=c++17", tabs: ["main.cpp"], active: "main.cpp", example: "x", layout: "side" }));
            const dir = await (await navigator.storage.getDirectory()).getDirectoryHandle("wasmcc_project", { create: true });
            const w = await (await dir.getFileHandle("main.cpp", { create: true })).createWritable();
            await w.write("int main() { return 6; }\n");
            await w.close();
        });
        await oldPage.goto(url + "playground/");
        await oldPage.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 30000 });
        if (!(await oldPage.isChecked('input[name="lang"][value="c++"]')) || !(await oldPage.textContent("#editor .cm-content")).includes("return 6;")) fail("an older C++ project did not move to the C++ side");
        await oldPage.check('input[name="lang"][value="c"]');
        await oldPage.waitForSelector('#editor-tabs button[title="main.c"]');
        await older.close();
        console.log("  [platform] an older C++ project is kept: PASSED");

        // Projects, settings and a program's data saved under the old name are copied, once.
        const renamed = await browser.newContext();
        const renamedPage = await renamed.newPage();
        await renamedPage.goto(url);
        await renamedPage.evaluate(async () => {
            localStorage.setItem("wasmicc-playground", JSON.stringify({ lang: "c", flags: "-std=c17", tabs: ["main.c"], active: "main.c", name: "Old work" }));
            localStorage.setItem("wasmicc-theme", "dark");
            localStorage.setItem("wasmicc_kv:score", "42");
            const root = await navigator.storage.getDirectory();
            for (const [folder, sub, file, text] of [["wasmicc_project", "", "main.c", "int main(void) { return 7; }\n"], ["wasmicc_project", "lib", "a.h", "int a;\n"], ["wasmicc_project_cpp", "", "main.cpp", "int main() { return 8; }\n"]]) {
                let dir = await root.getDirectoryHandle(folder, { create: true });
                if (sub) dir = await dir.getDirectoryHandle(sub, { create: true });
                const w = await (await dir.getFileHandle(file, { create: true })).createWritable();
                await w.write(text);
                await w.close();
            }
        });
        const openRenamed = async () => {
            await renamedPage.goto(url + "playground/");
            await renamedPage.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 30000 });
        };
        await openRenamed();
        const moved = await renamedPage.evaluate(async () => {
            const root = await navigator.storage.getDirectory();
            const read = async (folder, ...names) => { let d = await root.getDirectoryHandle(folder); while (names.length > 1) d = await d.getDirectoryHandle(names.shift()); return (await (await d.getFileHandle(names[0])).getFile()).text(); };
            return { editor: document.querySelector("#editor .cm-content").textContent, name: document.querySelector(".project-name").textContent, header: await read("wasmcc_project", "lib", "a.h"),
                cpp: await read("wasmcc_project_cpp", "main.cpp"), theme: localStorage.getItem("wasmcc-theme"), score: localStorage.getItem("wasmcc_kv:score") };
        });
        if (!moved.editor.includes("return 7;") || moved.name !== "Old work" || moved.header !== "int a;\n" || !moved.cpp.includes("return 8;") || moved.theme !== "dark" || moved.score !== "42") fail(`data saved under the old name: ${JSON.stringify(moved)}`);
        await renamedPage.evaluate(() => localStorage.setItem("wasmcc_kv:score", "43"));
        await openRenamed();
        if (await renamedPage.evaluate(() => localStorage.getItem("wasmcc_kv:score")) !== "43") fail("data saved under the old name was copied twice");
        await renamed.close();
        console.log("  [platform] projects saved under the old name are kept: PASSED");

        // Layout: the output moves below the editor and back; the file panel hides and shows (button and Ctrl+B).
        const layout = () => page.getAttribute("#work", "data-layout");
        const box = (sel) => page.locator(sel).boundingBox();
        const setLayout = async (value) => {
            await page.click("#btn-settings");
            await page.check(`input[name="layout"][value="${value}"]`);
            await page.keyboard.press("Escape");
        };
        await setLayout("bottom");
        if ((await layout()) !== "bottom") fail("the layout setting did not move the output below");
        let [ed, res] = [await box(".pg-editor"), await box(".pg-results")];
        if (!(res.y >= ed.y + ed.height - 1 && Math.abs(res.x - ed.x) < 2)) fail(`output is not below the editor: ${JSON.stringify({ ed, res })}`);
        // Dragging the splitter changes the split.
        const sp = await box("#splitter");
        await page.mouse.move(sp.x + sp.width / 2, sp.y + 2);
        await page.mouse.down();
        await page.mouse.move(sp.x + sp.width / 2, sp.y - 80, { steps: 4 });
        await page.mouse.up();
        const grown = await box(".pg-results");
        if (!(grown.height > res.height + 40)) fail(`dragging the splitter did not resize the output: ${res.height} -> ${grown.height}`);
        await setLayout("side");
        if ((await layout()) !== "side") fail("the layout setting did not move the output back beside the editor");
        [ed, res] = [await box(".pg-editor"), await box(".pg-results")];
        if (!(res.x >= ed.x + ed.width - 1)) fail("output is not beside the editor");
        if (!(await page.isVisible(".pg-files"))) await page.click("#btn-files");
        await page.click("#btn-files");
        if (await page.isVisible(".pg-files")) fail("the file panel did not hide");
        await page.click("#editor .cm-content");
        await page.keyboard.press("ControlOrMeta+B");
        if (!(await page.isVisible(".pg-files"))) fail("Ctrl+B did not show the file panel");
        console.log("  [platform] layout: output beside or below, splitter, file panel toggle: PASSED");

        await checkSmallWindows(browser, url, pages);
        console.log("  [platform] phones and small windows: menus slide in, pages fit, touch controls: PASSED");

        // Work offline, then reload with the network off and run.
        await page.click("#btn-settings");
        await page.check('.pg-settings input[name="theme"][value="system"]');
        if ((await page.getAttribute("html", "data-theme")) !== "light") fail("the System theme does not follow the system");
        await page.click("#btn-offline");
        await page.waitForFunction(() => document.getElementById("btn-offline").textContent === "Saved for offline use", null, { timeout: 30000 });
        await context.setOffline(true);
        await page.reload({ waitUntil: "load" });
        await page.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 20000 });
        await example("A SIMD loop");
        r = await runAndWait();
        if (!r.out.includes("out[10] = 11.0")) fail(`offline SIMD run: ${JSON.stringify(r)}`);
        await example("Decode an image (stb_image)");
        r = await runAndWait();
        if (!r.out.includes("decoded 16 x 12")) fail(`offline stb_image run: ${JSON.stringify(r)}`);
        await example("C++ containers");
        r = await runAndWait();
        if (!r.out.includes("the 3")) fail(`offline C++ run: ${JSON.stringify(r)}`);
        await context.setOffline(false);
        console.log(`  [platform] playground offline under ${BASE} (service worker): PASSED`);

        if (pageErrors.length > 0) fail(`page errors: ${pageErrors.join("; ")}`);

        await checkWebGpuTriangle(chromium, url, true);
        await checkWebGpuTriangle(chromium, url, false);
    } finally {
        await browser.close();
        server.close();
    }

    console.log("platform tests: ALL PASSED");
}

/** Opens a menu of the playground and picks an entry. */
async function openMenu(page, button, entry) {
    await page.click(button);
    await page.click(entry);
}

/** Sets the compiler flags in the build options. */
async function setBuildFlags(page, flags) {
    await page.click("#btn-options");
    if (!(await page.isVisible("#flags"))) await page.click("#raw summary");
    await page.fill("#flags", flags);
    await page.keyboard.press("Escape");
}

/** Opens a sample program in the playground by importing it as a .zip. */
async function loadSample(page, title) {
    const ex = EXAMPLES.find((e) => e.title === title);
    const files = { ...ex.files };
    for (const k of Object.keys(ex.fetch || {})) files[k] = fs.readFileSync(path.join(ROOT, "tests", "fixtures", k), "utf8");
    const name = `${title.replace(/[^\w+ ]/g, "")} ${loadSample.count = (loadSample.count || 0) + 1}`;
    await page.setInputFiles("#import-input", { name: `${name}.zip`, mimeType: "application/zip", buffer: Buffer.from(await createZip(files)) });
    await page.waitForFunction((n) => document.querySelector(".project-name").textContent === n, name);
    await setBuildFlags(page, ex.flags);
}

// Plays a tone and shows a gamepad: red for the A button with "up", green for a half-left stick, blue for waiting sound.
const SOUND_AND_GAMEPAD = `#include <math.h>
#include <wasm_audio.h>
#include <wasm_gfx.h>
#include <wasm_input.h>
#include <wasm_sys.h>

static float block[441];
static double phase;

static void frame(double ms) {
    (void)ms;
    while (audio_queued_frames() < 8820) {
        for (int i = 0; i < 441; i++, phase += 6.283185307 * 440 / 44100) block[i] = 0.2f * (float)sin(phase);
        if (audio_submit_pcm(block, 441) != 441) return;
    }
    gfx_clear(wasm_rgba(input_gamepad_buttons(0) == (WASM_GP_A | WASM_GP_UP) ? 255 : 0,
                        input_gamepad_axis(0, WASM_GP_AXIS_LX) == -0.5f ? 255 : 0, audio_queued_frames() > 0 ? 255 : 0, 255));
}

int main(void) {
    gfx_init(320, 240);
    if (audio_init(44100, 1, 0) != 0) return 1;
    sys_on_frame(frame);
    return 0;
}
`;

/** Lets a page's sound be measured with heard(), and gives it the gamepads in window.pads. */
async function watchSoundAndGamepads(page) {
    await page.addInitScript(() => {
        window.pads = [null, null, null, null];
        navigator.getGamepads = () => window.pads;
        const connect = AudioNode.prototype.connect;
        let analyser = null;
        AudioNode.prototype.connect = function (to, ...rest) {
            if (to instanceof AudioDestinationNode) {
                if (analyser?.context !== this.context) {
                    analyser = this.context.createAnalyser();
                    connect.call(analyser, to);
                }
                to = analyser;
            }
            return connect.call(this, to, ...rest);
        };
        let last = performance.now(), pause = 0; // the longest time between two frames, in ms
        requestAnimationFrame(function tick(now) { pause = Math.max(pause, now - last); last = now; requestAnimationFrame(tick); });
        // The last samples played: their peak, the largest step between two, and the pitch in Hz; and the longest pause.
        window.heard = () => {
            const s = new Float32Array(2048);
            if (analyser?.context.state === "running") analyser.getFloatTimeDomainData(s);
            let peak = 0, step = 0;
            const rises = [];
            for (let i = 1; i < s.length; i++) {
                peak = Math.max(peak, Math.abs(s[i]));
                step = Math.max(step, Math.abs(s[i] - s[i - 1]));
                if (s[i - 1] < 0 && s[i] >= 0) rises.push(i - s[i] / (s[i] - s[i - 1]));
            }
            const rate = analyser?.context.sampleRate ?? 0;
            return { peak, step, pause, pitch: rises.length > 1 ? (rises.length - 1) * rate / (rises.at(-1) - rises[0]) : 0 };
        };
    });
}

/** Waits until the page plays the 440 Hz tone, then checks for a second that it has no gaps or clicks. */
async function checkTone(page, where) {
    await page.waitForFunction(() => window.heard().peak > 0.19 && window.heard().step < 0.02, null, { timeout: 15000 })
        .catch(async () => fail(`${where}: no clean sound: ${JSON.stringify(await page.evaluate(() => window.heard()))}`));
    for (let i = 0; i < 25; i++) {
        const h = await page.evaluate(() => window.heard());
        if (h.peak < 0.19 || h.peak > 0.21 || h.step > 0.02 || Math.abs(h.pitch - 440) > 2) fail(`${where}: the tone is broken: ${JSON.stringify(h)}`);
        await page.waitForTimeout(40);
    }
}

/** Reads a pixel of the page's canvas. */
function canvasPixel(page, x, y) {
    return page.evaluate(([px, py]) => {
        const copy = new OffscreenCanvas(320, 240).getContext("2d");
        copy.drawImage(document.querySelector("canvas"), 0, 0);
        return [...copy.getImageData(px, py, 1, 1).data].slice(0, 3);
    }, [x, y]);
}

/** Checks SOUND_AND_GAMEPAD on a page that runs it: the tone, then a gamepad that is used and unplugged. */
async function checkSoundAndGamepad(page, where) {
    const shows = async (want) => {
        const end = Date.now() + 10000;
        let got;
        do { got = await canvasPixel(page, 160, 120); } while (String(got) !== String(want) && Date.now() < end);
        if (String(got) !== String(want)) fail(`${where}: the canvas shows ${got}, want ${want}`);
    };
    await shows([0, 0, 255]);
    await page.locator("canvas").click();
    await checkTone(page, where);
    await page.evaluate(() => {
        const buttons = Array.from({ length: 17 }, (_, i) => ({ pressed: i === 0 || i === 12, value: 0 }));
        window.pads = [{ buttons, axes: [-0.5, 0, 0, 0] }, null, null, null];
    });
    await shows([255, 255, 255]);
    await page.evaluate(() => { window.pads = [null, null, null, null]; });
    await shows([0, 0, 255]);
}

/** Checks sound and gamepads in the playground, and that sound ends with Stop but outlasts a normal end. */
async function checkPlaygroundSound(browser, url) {
    const page = await browser.newPage();
    page.on("pageerror", (e) => fail(`the playground with sound: ${e}`));
    await watchSoundAndGamepads(page);
    await page.goto(url + "playground/");
    await page.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 20000 });
    const run = async (text) => {
        await page.click("#editor .cm-content");
        await page.keyboard.press("ControlOrMeta+A");
        await page.keyboard.insertText(text);
        await page.click("#btn-run");
    };
    const silent = () => page.waitForFunction(() => window.heard().peak === 0, null, { timeout: 10000 });
    await run(SOUND_AND_GAMEPAD);
    await page.waitForSelector("#btn-run[data-state=stop]", { timeout: 15000 });
    await checkSoundAndGamepad(page, "the playground");
    await page.click("#btn-run");
    await page.waitForFunction(() => document.getElementById("output-status").textContent === "stopped");
    await silent();
    await run('#include <wasm_audio.h>\nstatic float s[44100];\nint main(void) {\n    for (int i = 0; i < 44100; i++) s[i] = i / 50 % 2 ? 0.2f : -0.2f;\n    audio_init(44100, 1, 0);\n    return audio_submit_pcm(s, 44100) != 44100;\n}\n');
    await page.waitForFunction(() => document.getElementById("output-status").textContent === "exited with code 0", null, { timeout: 15000 });
    await page.waitForFunction(() => window.heard().peak > 0.19, null, { timeout: 5000 });
    await silent();
    await page.close();
    console.log("  [platform] sound and gamepads in the playground: PASSED");
}

/** Compiles every program in docs.md and runs its pages in Chromium, so that the examples stay right. */
async function checkDocsExamples(browser, url, compiler, cppCompiler) {
    const blocks = [];
    let heading = "", open = null;
    for (const line of fs.readFileSync(path.join(ROOT, "docs.md"), "utf8").split(/\r?\n/)) {
        if (open) {
            if (line.startsWith("```")) { blocks.push({ ...open, text: open.lines.join("\n") + "\n" }); open = null; } else open.lines.push(line);
        } else if (line.startsWith("```")) open = { heading, lang: line.slice(3).trim(), lines: [] };
        else if (/^### /.test(line)) heading = line.slice(4);
    }

    const prints = { "wasm_sys.h": "run number 1\n", "wasm_mem.h": "81, 40 bytes used\n", "wasm_simd.h": "11 22 33 44\n", "The C++ library": "vector at: index 7 out of range for size 5" };
    const programs = blocks.filter((b) => b.lang === "c" || b.lang === "cpp");
    for (const b of programs) {
        const name = `/main.${b.lang}`;
        const flags = b.text.includes("wasm_simd.h") ? ["-msimd128"] : b.text.includes("webgpu.h") ? ["-lwebgpu"] : [];
        const r = await (b.lang === "cpp" ? cppCompiler : compiler).compile({ files: { [name]: b.text }, args: [...flags, name, "-o", "/out.wasm"] });
        if (!r.ok || r.diags.length) fail(`the program in docs.md, "${b.heading}", gives messages:\n${r.stderr}`);
        if (!(b.heading in prints)) continue;
        let out = "";
        const h = wasmccCreateHost({ kvMap: new Map(), onStdout: (t) => { out += t; }, onStderr: (t) => { out += t; } });
        const { instance } = await WebAssembly.instantiate(r.wasm, h.importObject);
        h.bindMemory(instance.exports.memory);
        try { runMain(instance); } catch (e) { if (b.lang !== "cpp") throw e; }
        if (!out.startsWith(prints[b.heading])) fail(`the program in docs.md, "${b.heading}", printed ${JSON.stringify(out)}`);
        delete prints[b.heading];
    }
    if (Object.keys(prints).length) fail(`docs.md has no program under ${Object.keys(prints)}`);

    // What each page must log, or the colour it must show at a place on its canvas.
    const near = (a, b) => a.every((v, i) => Math.abs(v - b[i]) < 8);
    const ball = async (at) => near(await at(160, 120), [255, 200, 0]) && near(await at(20, 20), [20, 20, 30]);
    const expected = {
        "Compile and run": [["hi", "exit status 0"], ["42"]],
        "Draw a frame": [ball],
        "Run in a worker": [ball],
        "wasm_audio.h": ["tone"],
        "wasm_js.h": [["hello from C", "HELLO FROM JAVASCRIPT"]],
        "wasm_gpu.h": [async (at) => near(await at(60, 50), [255, 80, 80])],
    };
    const pages = blocks.filter((b) => b.lang === "html");
    for (const b of pages) {
        const want = expected[b.heading]?.shift();
        if (!want) fail(`no expected result for the page in docs.md, "${b.heading}"`);
        const at = blocks.indexOf(b);
        const main = blocks.slice(0, at).findLast((x) => x.lang === "c" && /^\/\* main\.c/.test(x.text));
        const worker = blocks.slice(at).find((x) => x.text.startsWith("// worker.mjs"));
        const page = await browser.newPage();
        await watchSoundAndGamepads(page);
        const logs = [], errors = [];
        page.on("console", (m) => (m.type() === "error" ? errors : logs).push(m.text().trim()));
        page.on("pageerror", (e) => errors.push(String(e)));
        const serve = (name, type, body) => page.route(url + name, (route) => route.fulfill({ contentType: type, body }));
        await serve("example.html", "text/html", `<!doctype html><link rel="icon" href="data:,">${b.text}`);
        await serve("main.c", "text/plain", main?.text ?? "");
        await serve("worker.mjs", "text/javascript", worker?.text ?? "");
        await page.goto(url + "example.html");
        if (want === "tone") {
            await page.waitForFunction(() => document.querySelector("button").onclick);
            await page.click("button");
            await checkTone(page, `the page in docs.md, "${b.heading}"`);
            if (errors.length) fail(`the page in docs.md, "${b.heading}": ${errors}`);
            await page.close();
            continue;
        }
        const pixel = (x, y) => canvasPixel(page, x, y);
        const good = async () => (Array.isArray(want) ? want.every((w) => logs.includes(w)) : want(pixel));
        const end = Date.now() + 20000;
        while (!errors.length && !(await good()) && Date.now() < end) await page.waitForTimeout(100);
        if (errors.length || !(await good())) fail(`the page in docs.md, "${b.heading}", does not work: ${JSON.stringify({ errors, logs })}`);
        if (want === ball) {
            await page.locator("canvas").focus();
            await page.keyboard.down("ArrowRight");
            const moved = Date.now() + 10000;
            while (near(await pixel(160, 120), [255, 200, 0]) && Date.now() < moved) await page.waitForTimeout(50);
            if (near(await pixel(160, 120), [255, 200, 0])) fail(`the arrow keys do not move the ball of docs.md, "${b.heading}"`);
            // The same page, with a program that uses sound and a gamepad.
            await serve("main.c", "text/plain", SOUND_AND_GAMEPAD);
            await page.goto(url + "example.html");
            await checkSoundAndGamepad(page, `the page in docs.md, "${b.heading}"`);
            if (errors.length) fail(`the page in docs.md, "${b.heading}": ${errors}`);
        }
        await page.close();
    }
    if (Object.values(expected).some((e) => e.length)) fail("docs.md lacks a page that the tests expect");
    console.log(`  [platform] docs.md: ${programs.length} programs and ${pages.length} pages work: PASSED`);
}

/** Checks the docs and the playground on phone, tablet and small desktop windows. */
async function checkSmallWindows(browser, url, pages) {
    await Promise.all([[320, 568, true], [360, 740, true], [740, 360, true], [768, 1024, true], [700, 480, false]].map(async ([width, height, touch]) => {
        const context = await browser.newContext({ viewport: { width, height }, hasTouch: touch, isMobile: touch });
        const page = await context.newPage();
        const size = `${width}x${height}`;
        const shown = (sel) => page.locator(sel).isVisible();
        const box = (sel) => page.locator(sel).boundingBox();
        const checkWidth = async (name) => {
            const extra = await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);
            if (extra > 0) fail(`${name} is ${extra} px wider than a ${size} window`);
        };

        // Docs: no page is wider than the window; the page list opens from its button and closes again.
        for (const file of pages) {
            await page.goto(url + file);
            await checkWidth(file);
        }
        await page.goto(url);
        if (await shown(".sidebar")) fail(`the docs page list covers the text at ${size}`);
        await page.click("#btn-menu");
        await page.waitForSelector(".sidebar", { state: "visible" });
        await page.keyboard.press("Escape");
        await page.waitForSelector(".sidebar", { state: "hidden" });
        await page.click("#btn-menu");
        await page.click(".sidebar >> text=API reference");
        await page.waitForURL(/api-reference\.html$/);

        // Playground: the page fits the window, with the editor and the output both in view, or on a phone one at a time.
        await page.goto(url + "playground/");
        await page.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 30000 });
        await checkWidth("the playground");
        if (await shown(".pg-files")) fail(`the file panel starts open at ${size}`);
        const phone = width <= 600;
        const ed = await box("#editor");
        if (phone && await shown(".pg-panels")) fail(`the code and the output are not apart at ${size}`);
        if (phone) await page.click("#view-output");
        const res = await box(".pg-panels");
        if (phone) await page.click("#view-code");
        if (ed.height < 100 || res.height < 60 || res.y + res.height > height + 1) fail(`editor or output does not fit ${size}: ${JSON.stringify({ ed, res })}`);
        // The file panel slides over the editor; a click beside it or picking a file closes it.
        await page.click("#btn-files");
        if (!(await shown(".pg-files")) || (await box("#editor")).width !== ed.width) fail(`the file panel does not open over the editor at ${size}`);
        const act = page.locator('#file-list .act').first();
        if (touch && !(await act.isVisible())) fail("a file's menu button needs a mouse to show");
        await page.mouse.click(width - 5, height / 2);
        if (await shown(".pg-files")) fail(`a click beside the file panel does not close it at ${size}`);
        await page.click("#btn-files");
        await page.click('#file-list button[title="main.c"]');
        if (await shown(".pg-files")) fail(`picking a file does not close the file panel at ${size}`);
        await page.click("#btn-run");
        await page.waitForFunction(() => /exited with code 0/.test(document.getElementById("output-status").textContent), null, { timeout: 30000 });
        if (phone && !(await shown("#output"))) fail("Run does not show the output on a phone");
        // The menus fit the window.
        for (const id of ["options", "settings"]) {
            if (phone) { await page.click("#btn-more"); await page.click(`[data-open=${id}]`); } else await page.click(`#btn-${id}`);
            const at = await box(`#${id}`);
            if (at.x < 0 || at.y < 0 || at.x + at.width > width + 1 || at.y + at.height > height + 1) fail(`${id} does not fit ${size}: ${JSON.stringify(at)}`);
            await page.keyboard.press("Escape");
        }
        await context.close();
    }));
}

// Edge draws both WebGPU and the page in software with these, so no GPU is needed.
const SOFTWARE_GPU = ["--enable-features=Vulkan", "--use-vulkan=swiftshader", "--use-webgpu-adapter=swiftshader", "--use-angle=swiftshader",
    "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"];

/**
 * Runs the WebGPU example and checks the triangle's pixels, on a software GPU or on the real one.
 * Playwright's Chromium cannot create a WebGPU device on Windows (it lacks dxcompiler.dll), so this
 * uses an installed Microsoft Edge. Without a real GPU, Edge leaves WebGPU out of screenshots unless
 * it also draws the page with the software GPU, so the real GPU check is skipped there.
 */
async function checkWebGpuTriangle(chromium, url, software) {
    const where = software ? "a software GPU" : "the real GPU";
    let browser;
    try {
        browser = await chromium.launch({ channel: "msedge", headless: true, args: ["--enable-unsafe-webgpu", ...(software ? SOFTWARE_GPU : [])] });
    } catch {
        console.log(`  [platform] WebGPU triangle on ${where}: SKIPPED (Microsoft Edge not installed)`);
        return;
    }
    try {
        const page = await browser.newPage();
        await page.goto(url + "playground/");
        await page.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 30000 });
        const gpu = await page.evaluate(async () => {
            const adapter = await navigator.gpu?.requestAdapter().catch(() => null);
            const device = await adapter?.requestDevice().catch(() => null);
            return { device: Boolean(device), software: adapter?.info.isFallbackAdapter, name: `${adapter?.info.vendor} ${adapter?.info.architecture}` };
        });
        if (software && !gpu.device) { fail(`WebGPU triangle on ${where}: no WebGPU device`); return; }
        if (!software && (!gpu.device || gpu.software)) {
            console.log(`  [platform] WebGPU triangle on ${where}: SKIPPED (this machine has none)`);
            return;
        }
        await loadSample(page, "A WebGPU triangle");
        await page.click("#btn-run");
        await page.waitForFunction(() => /WebGPU device ready|not available|trapped/.test(document.getElementById("output").textContent), null, { timeout: 30000 });
        const out = await page.textContent("#output");
        if (!out.includes("WebGPU device ready")) { fail(`WebGPU example on ${where}: ${out}`); return; }
        await page.waitForTimeout(500);
        const shot = (await page.locator("#canvas").screenshot()).toString("base64");
        // The triangle covers half of 192 x 132 pixels of the 320 x 240 canvas; the rest is near-black.
        const px = await page.evaluate(async (b64) => {
            const img = new Image();
            img.src = `data:image/png;base64,${b64}`;
            await img.decode();
            const c = new OffscreenCanvas(img.width, img.height);
            const g = c.getContext("2d");
            g.drawImage(img, 0, 0);
            const d = g.getImageData(0, 0, img.width, img.height).data;
            let light = 0, dark = 0;
            for (let i = 0; i < d.length; i += 4) {
                if (d[i] > 230 && d[i + 1] > 230) light++;
                else if (d[i] < 20 && d[i + 1] < 20) dark++;
            }
            return { light, dark };
        }, shot);
        if (Math.abs(px.light - 12672) > 400 || px.dark < 60000) fail(`WebGPU triangle pixels on ${where} (${gpu.name}): ${JSON.stringify(px)}`);
        else console.log(`  [platform] WebGPU triangle on ${where} (Microsoft Edge, ${gpu.name}): PASSED`);
    } finally {
        await browser.close();
    }
}

if (import.meta.url === pathToFileURL(process.argv[1] || "").href) {
    await runPlatformTests();
}
