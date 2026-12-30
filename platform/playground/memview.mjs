// The Memory tab: the size of linear memory, the stack pointer after the run, the program's variables
// and a hex view.
import { globalVars, readValue, stackVars, typeText } from "./debuginfo.mjs";

const ROWS = 16, COLS = 16;
const FRAMES_LIMIT = 50; // running functions shown with their variables

const hex = (n, w) => n.toString(16).padStart(w, "0");

/** Renders 16 rows of memory starting at addr as text lines; the byte at sp is marked. */
export function hexDump(bytes, addr, sp = -1) {
    const lines = [];
    const start = Math.max(0, Math.min(addr - (addr % COLS), Math.max(0, bytes.length - ROWS * COLS)));
    for (let r = 0; r < ROWS; r++) {
        const base = start + r * COLS;
        if (base >= bytes.length) break;
        let h = "", a = "";
        for (let c = 0; c < COLS; c++) {
            const i = base + c;
            if (i >= bytes.length) { h += "   "; continue; }
            const b = bytes[i];
            const cell = hex(b, 2);
            h += (i === sp ? `<span class="sp">${cell}</span>` : cell) + (c === 7 ? "  " : " ");
            a += b >= 32 && b < 127 ? String.fromCharCode(b).replace(/[&<>]/g, (x) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;" }[x])) : ".";
        }
        lines.push(`<span class="addr">${hex(base, 8)}</span>  ${h} ${a}`);
    }
    return lines.join("\n");
}

/** One variable or part of one as a row that opens to show its parts; goTo shows an address in the hex view. */
function varRow(info, view, v, goTo) {
    const value = v.text !== undefined ? { text: v.text, parts: [] } : readValue(info, view, v.type, v.addr);
    const row = document.createElement(value.parts.length ? "summary" : "div");
    row.className = "row";
    const add = (tag, className, text) => {
        const el = document.createElement(tag);
        el.className = className;
        el.textContent = text;
        row.append(el, " ");
        return el;
    };
    add("b", "name", v.name);
    if (v.type) add("span", "type", typeText(v.type));
    add("span", "value", value.text || (value.parts.length || !v.size ? "" : `(${v.size} bytes)`));
    const at = add("button", "at", "0x" + hex(v.addr, 8));
    at.type = "button";
    at.title = "Show these bytes below";
    at.addEventListener("click", (e) => { e.preventDefault(); goTo(v.addr); });
    if (!value.parts.length) return row;
    const details = document.createElement("details");
    details.append(row);
    details.addEventListener("toggle", () => { // the parts are made when they are first shown, as lists can be circular
        if (!details.open || details.children.length > 1) return;
        const parts = document.createElement("div");
        parts.className = "parts";
        parts.append(...value.parts.map((p) => varRow(info, view, p, goTo)));
        details.append(parts);
    });
    return details;
}

/** Fills el with the program's variables: globals, and after a trap those of each running function. */
function renderVars(el, { bytes, sp, debug, debugError, stack }, goTo) {
    const add = (tag, text) => el.appendChild(Object.assign(document.createElement(tag), { textContent: text }));
    if (debugError) add("p", `The debug records cannot be read: ${debugError}`);
    if (!debug) return;
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const group = (title, vars) => {
        if (!vars.length) return;
        add("h3", title);
        el.append(...vars.map((v) => varRow(debug, view, v, goTo)));
    };
    const frames = stack ? stackVars(debug, stack, sp) : [];
    if (!frames) add("p", "The variables of the running functions are not shown, because their place on the stack is not certain.");
    const known = (frames ?? []).filter((f) => f.vars.length > 0);
    for (const f of known.slice(0, FRAMES_LIMIT)) group(`In ${f.name}`, f.vars);
    if (known.length > FRAMES_LIMIT) add("p", `${known.length - FRAMES_LIMIT} more calls are not shown.`);
    group("Global and static variables", globalVars(debug));
}

/**
 * Fills container with the memory view for a snapshot { bytes, sp, stackSize, debug, debugError, stack }: sp and
 * stackSize are -1 when unknown, debug comes from readDebugInfo, and stack is trapFrames(err) after a trap.
 */
export function renderMemoryView(container, { bytes, sp = -1, stackSize = -1, debug = null, debugError, stack }) {
    if (!bytes) { container.textContent = "This program has no memory."; return; }
    const kb = (n) => `${(n / 1024).toLocaleString("en", { maximumFractionDigits: 1 })} KB`;
    const bar = stackSize > 0 ? `<div class="pg-mem-bar" aria-hidden="true"><i style="width:${100 * stackSize / bytes.length}%"></i></div>
<div class="pg-mem-key"><span>stack ${kb(stackSize)}</span><span>globals, heap and free ${kb(bytes.length - stackSize)}</span></div>` : "";
    container.innerHTML = `${bar}
<div class="pg-vars"></div>
<div class="pg-mem-controls"><label for="mem-addr">Address</label><input id="mem-addr" spellcheck="false" value="0x${hex(sp >= 0 ? Math.max(0, sp - 64) : 0, 8)}">
<button type="button" class="pg-btn" data-go="sp">Stack</button>${stackSize > 0 ? '<button type="button" class="pg-btn" data-go="data">Data</button>' : ""}</div>
<pre class="pg-hex"></pre>`;
    const input = container.querySelector("#mem-addr");
    const pre = container.querySelector(".pg-hex");
    const show = () => {
        const v = parseInt(input.value.replace(/^0x/i, ""), 16);
        pre.innerHTML = hexDump(bytes, Number.isFinite(v) ? v : 0, sp);
    };
    input.addEventListener("change", show);
    container.querySelectorAll("button[data-go]").forEach((b) => b.addEventListener("click", () => {
        input.value = "0x" + hex(b.dataset.go === "sp" ? Math.max(0, sp - 64) : stackSize, 8);
        show();
    }));
    renderVars(container.querySelector(".pg-vars"), { bytes, sp, debug, debugError, stack }, (addr) => {
        input.value = "0x" + hex(addr, 8);
        show();
        pre.scrollIntoView({ block: "nearest" });
    });
    show();
}
