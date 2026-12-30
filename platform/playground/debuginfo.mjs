// Reads the "wasmicc.debug" section of a program built with -g and shows the values in its memory.
//
// A type is the text the program would use, such as "std::vector<int> &". The section describes the
// classes and enums; everything else follows from the text.

const STACK_TOP = 65536;
const TEXT_LIMIT = 200;  // characters shown of a string
const PARTS_LIMIT = 100; // elements shown of an array or vector

const int = (size, isSigned) => ({ size, read: (v, at) => v[`get${size === 8 ? "Big" : ""}${isSigned ? "Int" : "Uint"}${size * 8}`](at, true) });
const char = (size) => ({ ...int(size, false), isChar: true });

const NUMBERS = {
    "bool": { size: 1, read: (v, at) => v.getUint8(at) !== 0 },
    "char": char(1), "char16_t": char(2), "char32_t": char(4), "wchar_t": char(4),
    "signed char": int(1, true), "unsigned char": int(1, false), "short": int(2, true), "unsigned short": int(2, false),
    "int": int(4, true), "unsigned int": int(4, false), "long": int(4, true), "unsigned long": int(4, false),
    "long long": int(8, true), "unsigned long long": int(8, false),
    "float": { size: 4, read: (v, at) => Number(v.getFloat32(at, true).toPrecision(7)) },
    "double": { size: 8, read: (v, at) => v.getFloat64(at, true) },
    "std::nullptr_t": { size: 4, read: () => "nullptr" },
};
// The names that C programs have in their records.
Object.assign(NUMBERS, {
    uchar: NUMBERS["unsigned char"], ushort: NUMBERS["unsigned short"], uint: NUMBERS["unsigned int"], ulong: NUMBERS["unsigned long"],
    llong: NUMBERS["long long"], ullong: NUMBERS["unsigned long long"], ptr: { size: 4, read: (v, at) => hex(v.getUint32(at, true)) },
});
NUMBERS["long double"] = NUMBERS.double;

const hex = (n) => "0x" + n.toString(16).padStart(8, "0");

/** The debug records of a WebAssembly.Module; null when it was not built with -g. */
export function readDebugInfo(mod) {
    const section = WebAssembly.Module.customSections(mod, "wasmicc.debug")[0];
    if (!section) return null;
    const bytes = new Uint8Array(section);
    let at = 8;
    const byte = () => {
        if (at >= bytes.length) throw new Error("the debug records end too early");
        return bytes[at++];
    };
    const num = () => {
        let value = 0, scale = 1, b;
        do { b = byte(); value += (b & 127) * scale; scale *= 128; } while (b & 128);
        return value;
    };
    const text = () => {
        const len = num();
        at += len;
        if (at > bytes.length) throw new Error("the debug records end too early");
        return new TextDecoder().decode(bytes.subarray(at - len, at));
    };
    const list = (read) => Array.from({ length: num() }, read);
    if (new TextDecoder().decode(bytes.subarray(0, 4)) !== "WDBG" || bytes[4] !== 1) throw new Error("unknown debug record format");

    const info = { globals: [], funcs: new Map(), classes: new Map(), enums: new Map(), isCpp: false };
    info.globals = list(() => ({ name: text(), addr: num(), size: num(), type: text() }));
    for (const f of list(() => ({ index: num(), name: text(), frameSize: num(), vars: list(() => ({ name: text(), offset: num(), size: num(), type: text() })) }))) {
        info.funcs.set(f.index, f);
    }
    for (const [kind, name, detail] of list(() => [byte(), text(), text()])) {
        const [head, ...lines] = detail.split("\n");
        const rows = lines.map((line) => line.split("\t"));
        if (kind === 0) info.isCpp = true;
        // Two files may use one name for different types; then nothing is known about it.
        if (kind === 1) {
            const parts = rows.map(([offset, part, type, bit, width]) => ({ offset: +offset, name: part, type, bit: +bit, width: width && +width }));
            info.classes.set(name, info.classes.has(name) ? null : { size: +head, parts });
        }
        if (kind === 2) info.enums.set(name, info.enums.has(name) ? null : { base: head, names: new Map(rows.map(([n, v]) => [v, n])) });
    }
    return info;
}

/** Splits a type into what it is made of: { kind, of?, count?, size }. The size is 0 when it is not known. */
function typeOf(info, type) {
    const name = type.replace(/^(const |volatile )+/, "");
    const array = name.match(/^(.*?)((?:\[\d+\])+)$/);
    const arrayOfWrapped = name.match(/^(.*) \(\*\[(\d+)\]((?:\[\d+\])*)\)(\(.*\)|(?:\[\d+\])+)$/);
    if (arrayOfWrapped) return { kind: "array", of: `${arrayOfWrapped[1]} (*${arrayOfWrapped[3]})${arrayOfWrapped[4]}`, count: +arrayOfWrapped[2], size: 4 * [arrayOfWrapped[2], ...arrayOfWrapped[3].match(/\d+/g) ?? []].reduce((n, c) => n * c, 1) };
    const wrapped = name.match(/^(.*) \((\*|&&?)(?:const)?\)(\(.*\)|(?:\[\d+\])+)$/);
    if (wrapped) return wrapped[3][0] === "(" ? { kind: "function", size: 4 } : { kind: "pointer", of: wrapped[1] + wrapped[3], isRef: wrapped[2] !== "*", size: 4 };
    if (array && !array[1].endsWith(")")) {
        const [first, ...rest] = array[2].match(/\[\d+\]/g);
        const of = array[1] + rest.join(""), count = +first.slice(1, -1);
        return { kind: "array", of, count, size: count * typeOf(info, of).size };
    }
    const pointer = name.match(/^(.*[^:&* ]|.*[*]) ?(\*|&&?)(?:const)?$/);
    if (pointer) return { kind: "pointer", of: pointer[1], isRef: pointer[2] !== "*", size: 4 };
    if (NUMBERS[name]) return { kind: "number", name, size: NUMBERS[name].size };
    const cls = info.classes.get(name), en = info.enums.get(name);
    if (cls) return { kind: "class", name, cls, size: cls.size };
    if (en) return { kind: "enum", en, size: typeOf(info, en.base).size };
    return { kind: "unknown", size: 0 };
}

/** The type as shown to people: lambdas, unnamed classes and classes inside functions lose their numbers. */
export const typeText = (type) => type.replace(/__lambda_\d+/g, "lambda").replace(/__unnamed_\d+/g, "(unnamed)").replaceAll("__wasmicc::", "").replace(/\.\d+(?=::)/g, "");

function charText(code, quote) {
    const known = { 0: "\\0", 9: "\\t", 10: "\\n", 13: "\\r", 34: quote === '"' ? '\\"' : '"', 39: quote === "'" ? "\\'" : "'", 92: "\\\\" }[code];
    if (known) return known;
    return code < 32 || code === 127 || code > 0x10ffff ? `\\x${code.toString(16)}` : String.fromCodePoint(code);
}

/** Reads count characters, or up to the end mark when count is not given; null when they are outside memory. */
function quoted(view, addr, type, count) {
    const { size, read } = NUMBERS[type], codes = [];
    for (let i = 0; i < (count ?? Infinity); i++) {
        if (addr + (i + 1) * size > view.byteLength) return null;
        const code = read(view, addr + i * size);
        if (count === undefined && code === 0) break;
        if (i === TEXT_LIMIT) return `${quote(codes, size)}...`;
        codes.push(code);
    }
    return quote(codes, size);
}

function quote(codes, size) {
    if (size > 1) return `"${codes.map((c) => charText(c, '"')).join("")}"`;
    // UTF-8 text keeps its letters; bytes that are not UTF-8 show as the replacement mark.
    return `"${Array.from(new TextDecoder().decode(new Uint8Array(codes)), (c) => charText(c.codePointAt(0), '"')).join("")}"`;
}

const isInside = (view, addr, size) => addr >= 0 && addr + size <= view.byteLength;
const part = (cls, name) => cls?.parts.find((p) => p.name === name);

/** The address and layout of a member that is a class itself, as the library's containers have. */
function inner(info, cls, addr, name) {
    const p = part(cls, name), t = p && typeOf(info, p.type);
    return t?.kind === "class" ? { cls: t.cls, addr: addr + p.offset } : null;
}

const word = (view, at, name) => view.getUint32(at.addr + part(at.cls, name).offset, true);

/** The value of a library class by its meaning; undefined for other classes. */
function libraryValue(info, view, name, cls, addr) {
    const make = (n, type, at) => ({ name: n, type, addr: at });
    if (/^std::vector</.test(name)) {
        const at = inner(info, cls, addr, "my_");
        if (!at) return undefined;
        if (part(at.cls, "words")) { // vector<bool>
            const data = word(view, at, "data"), size = word(view, at, "size");
            if (size > word(view, at, "words") * 32 || !isInside(view, data, Math.ceil(size / 32) * 4)) return { text: "(not a vector now)", parts: [] };
            const bit = (i) => ((view.getUint32(data + (i >> 5) * 4, true) >>> (i & 31)) & 1) !== 0;
            return { text: `${size} element${size === 1 ? "" : "s"}`, parts: Array.from({ length: Math.min(size, PARTS_LIMIT) }, (_, i) => ({ name: `[${i}]`, type: "bool", addr: data + (i >> 5) * 4, text: String(bit(i)) })) };
        }
        const first = word(view, at, "first"), last = word(view, at, "last"), limit = word(view, at, "limit");
        const of = typeOf(info, part(at.cls, "first").type).of, size = typeOf(info, of).size;
        if (first > last || last > limit || limit > view.byteLength || (size && (last - first) % size)) return { text: "(not a vector now)", parts: [] };
        if (!size) return undefined;
        const count = (last - first) / size;
        return { text: `${count} element${count === 1 ? "" : "s"}`, parts: Array.from({ length: Math.min(count, PARTS_LIMIT) }, (_, i) => make(`[${i}]`, of, first + i * size)) };
    }
    if (/^std::(\w*string$|basic_string<)/.test(name)) {
        const at = inner(info, cls, addr, "text_"), heap = at && inner(info, at.cls, at.addr, "heap"), local = at && inner(info, at.cls, at.addr, "local");
        if (!heap || !local) return undefined;
        const mark = view.getUint8(local.addr), type = typeOf(info, part(heap.cls, "data").type).of;
        const text = mark & 1 ? quoted(view, word(view, heap, "data"), type, word(view, heap, "size"))
            : (mark >> 1) * NUMBERS[type].size < local.cls.size ? quoted(view, local.addr + part(local.cls, "data").offset, type, mark >> 1) : null;
        return { text: text ?? "(not a string now)", parts: [] };
    }
    if (/^std::unique_ptr</.test(name)) {
        const at = inner(info, cls, addr, "own_");
        if (!at || !part(at.cls, "ptr")) return undefined;
        const p = part(at.cls, "ptr");
        return readValue(info, view, p.type, at.addr + p.offset);
    }
    return undefined;
}

/** How far the pointer to a virtual table is from the start of a class; -1 when there is none. */
function virtualOffset(info, cls) {
    const own = part(cls, ":virtual"), base = part(cls, ":base");
    if (own) return own.offset;
    const below = base ? virtualOffset(info, info.classes.get(base.type)) : -1;
    return below < 0 ? -1 : base.offset + below;
}

/** The object behind a pointer to a class, by the class it was made as. */
function wholeObject(info, view, type, addr) {
    const t = typeOf(info, type);
    const off = t.kind === "class" ? virtualOffset(info, t.cls) : -1;
    if (off < 0 || !isInside(view, addr + off, 4)) return { type, addr };
    const table = view.getUint32(addr + off, true);
    const made = info.globals.find((g) => g.addr === table && g.type.startsWith("virtual table of "))?.type.slice(17);
    for (let name = made, down = 0; info.classes.get(name);) {
        if (name === type.replace(/^(const |volatile )+/, "")) return { type: made, addr: addr - down };
        const base = part(info.classes.get(name), ":base");
        if (!base) break;
        down += base.offset;
        name = base.type;
    }
    return { type, addr };
}

/**
 * The value of an object: { text, parts }, where each part is { name, type, addr } and may be read the
 * same way; one that has a text already is not in memory on its own. view is a DataView of the memory.
 */
export function readValue(info, view, type, addr) {
    const t = typeOf(info, type);
    if (!isInside(view, addr, Math.max(t.size, 1))) return { text: "(outside memory)", parts: [] };
    switch (t.kind) {
    case "number": {
        const n = NUMBERS[t.name], v = n.read(view, addr);
        return { text: n.isChar ? `'${charText(v, "'")}' (${v})` : Object.is(v, -0) ? "-0" : String(v), parts: [] };
    }
    case "enum": {
        const v = String(NUMBERS[t.en.base].read(view, addr));
        return { text: t.en.names.has(v) ? `${t.en.names.get(v)} (${v})` : v, parts: [] };
    }
    case "array": {
        const size = t.count ? t.size / t.count : 0, element = typeOf(info, t.of);
        const isText = element.kind === "number" && NUMBERS[element.name].isChar;
        const end = isText ? Array.from({ length: t.count }, (_, i) => NUMBERS[element.name].read(view, addr + i * size)).indexOf(0) : -1;
        return {
            text: isText ? quoted(view, addr, element.name, end < 0 ? t.count : end) : `${t.count} element${t.count === 1 ? "" : "s"}`,
            parts: isText || !size ? [] : Array.from({ length: Math.min(t.count, PARTS_LIMIT) }, (_, i) => ({ name: `[${i}]`, type: t.of, addr: addr + i * size })),
        };
    }
    case "pointer": {
        const to = view.getUint32(addr, true), target = wholeObject(info, view, t.of, to), known = typeOf(info, target.type);
        if (to === 0) return { text: "nullptr", parts: [] };
        if (!known.size) return { text: hex(to), parts: [] };
        if (!isInside(view, target.addr, known.size)) return { text: `${hex(to)} (outside memory)`, parts: [] };
        const text = known.kind === "number" && NUMBERS[known.name].isChar && !t.isRef ? quoted(view, to, known.name) : null;
        return { text: text ? `${hex(to)} ${text}` : hex(to), parts: text ? [] : [{ name: t.isRef ? "&" : "*", ...target }] };
    }
    case "function":
        return { text: view.getUint32(addr, true) ? `function ${view.getUint32(addr, true)}` : "nullptr", parts: [] };
    case "class": {
        const known = libraryValue(info, view, t.name, t.cls, addr);
        if (known) return known;
        const parts = [];
        for (const p of t.cls.parts) {
            if (p.name === ":virtual") {
                const table = view.getUint32(addr + p.offset, true);
                parts.push({ name: "(virtual table)", type: "", addr: addr + p.offset, text: info.globals.find((g) => g.addr === table)?.type.replace(/^virtual table of /, "") || hex(table) });
            } else if (p.name === ":base") {
                if (info.classes.get(p.type)?.parts.length !== 0) parts.push({ name: "(base)", type: p.type, addr: addr + p.offset });
            } else if (p.width !== undefined) {
                parts.push({ name: p.name, type: `${p.type} : ${p.width}`, addr: addr + p.offset, text: bitField(info, view, p, addr) });
            } else {
                parts.push({ name: p.name, type: p.type, addr: addr + p.offset });
            }
        }
        return { text: "", parts };
    }
    default:
        return { text: "", parts: [] };
    }
}

function bitField(info, view, p, addr) {
    const t = typeOf(info, p.type), base = t.kind === "enum" ? t.en.base : p.type.replace(/^(const |volatile )+/, "");
    let raw = 0n;
    for (let i = 0; i < t.size; i++) raw |= BigInt(view.getUint8(addr + p.offset + i)) << BigInt(8 * i);
    raw = BigInt.asUintN(p.width, raw >> BigInt(p.bit));
    if (base === "bool") return String(raw !== 0n);
    const value = String(/^unsigned|^char/.test(base) ? raw : BigInt.asIntN(p.width, raw));
    return t.kind === "enum" && t.en.names.has(value) ? `${t.en.names.get(value)} (${value})` : value;
}

/** The user's global and static variables, without those of the library. */
export function globalVars(info) {
    if (!info.isCpp) return info.globals.filter((g) => g.type !== "" && !/^(_|\.|g_)/.test(g.name));
    return info.globals.filter((g) => g.type !== "" && !/^(_|\.|std::|virtual table of )/.test(g.name) && typeOf(info, g.type).size > 0);
}

/**
 * The functions that were running at a trap, innermost first, with their variables in memory:
 * [{ name, vars: [{ name, type, addr }] }]. calls are the function indices of trapFrames(err). Returns null
 * when the frames do not add up to the stack pointer, so that no wrong value is ever shown.
 */
export function stackVars(info, calls, sp) {
    const funcs = calls.map((c) => info.funcs.get(c.index)).filter(Boolean);
    const room = (f) => (f.frameSize + 15) & ~15;
    const total = funcs.reduce((n, f) => n + room(f), 0);
    const isTooDeep = funcs.length > 0 && total !== STACK_TOP - sp && total - room(funcs[0]) === STACK_TOP - sp; // no room for the last one
    if (total !== STACK_TOP - sp && !isTooDeep) return null;
    let base = sp;
    return funcs.map((f, i) => {
        if (isTooDeep && i === 0) return { name: f.name, vars: [] };
        const at = base;
        base += room(f);
        return { name: f.name, vars: f.vars.filter((v) => !v.name.startsWith("_")).map((v) => ({ name: v.name, type: v.type, addr: at + v.offset, size: v.size })) };
    });
}
