// Worker of external_tests.mjs: runs compiled test programs and posts how each one ended.
import fs from "node:fs";
import { parentPort } from "node:worker_threads";
import { wasmiccCreateHost, runMain } from "../../platform/host_abi/wasmicc_host.mjs";

parentPort.on("message", async (wasm) => {
    let err = "";
    const host = wasmiccCreateHost({ stdin: "", onStdout: () => {}, onStderr: (t) => { if (err.length < 2000) err += t; } });
    try {
        const { instance } = await WebAssembly.instantiate(fs.readFileSync(wasm), host.importObject);
        if (instance.exports.memory) host.bindMemory(instance.exports.memory);
        parentPort.postMessage({ rc: runMain(instance), err });
    } catch (e) {
        parentPort.postMessage({ rc: null, err: `${err.trim()} ${e instanceof WebAssembly.CompileError ? "invalid wasm" : "trap"}: ${e.message}`.trim() });
    }
});
