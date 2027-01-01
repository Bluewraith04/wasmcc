// Locates the native wasmcc binaries built by xmake for the current platform.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

export const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");

const PLAT = { win32: "windows", linux: "linux", darwin: "macosx" }[process.platform] || process.platform;
const ARCHES = { x64: ["x64", "x86_64"], arm64: ["arm64", "arm64-v8a"], ia32: ["x86", "i386"] }[process.arch] || [process.arch];

/** File extension for native executables on this platform. */
export const EXE_EXT = process.platform === "win32" ? ".exe" : "";

function findBinDir() {
    if (process.env.WASMCC_BIN_DIR) return path.resolve(process.env.WASMCC_BIN_DIR);
    for (const arch of ARCHES) {
        const dir = path.join(ROOT, "build", PLAT, arch, "release");
        if (fs.existsSync(path.join(dir, `wasmcc${EXE_EXT}`))) return dir;
    }
    return path.join(ROOT, "build", PLAT, ARCHES[0], "release");
}

/** xmake release output folder (override with WASMCC_BIN_DIR). */
export const BIN_DIR = findBinDir();
export const WASMCC = path.join(BIN_DIR, `wasmcc${EXE_EXT}`);
export const WASMCCPP = path.join(BIN_DIR, `wasmcc++${EXE_EXT}`);
