// Writes build/dist/cpp_limitations.md from the C++ checks in tests/feature_corpus_cpp.mjs.
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";

const ROOT = process.cwd();
const HEADERS_DIR = path.join(ROOT, "lang", "cpp", "headers");
const OUT_MD = path.join(ROOT, "build", "dist", "cpp_limitations.md");
const { CPP_FEATURES } = await import(pathToFileURL(path.join(ROOT, "tests", "feature_corpus_cpp.mjs")).href);
const { CPP_NEGATIVE } = await import(pathToFileURL(path.join(ROOT, "tests", "cpp_corpus_negative.mjs")).href);
const { CPP_TUTORIAL } = await import(pathToFileURL(path.join(ROOT, "tests", "cpp_corpus_tutorial.mjs")).href);
const { CPP_EXAMPLES } = await import(pathToFileURL(path.join(ROOT, "tests", "cpp_corpus_examples.mjs")).href);
const { CPP_DSA } = await import(pathToFileURL(path.join(ROOT, "tests", "cpp_corpus_dsa.mjs")).href);
const { CPP_NUMERIC } = await import(pathToFileURL(path.join(ROOT, "tests", "cpp_corpus_numeric.mjs")).href);
const { CPP_STREAMS } = await import(pathToFileURL(path.join(ROOT, "tests", "cpp_corpus_streams.mjs")).href);

const ALL_CPP = [...CPP_FEATURES, ...CPP_TUTORIAL, ...CPP_EXAMPLES, ...CPP_DSA, ...CPP_NUMERIC, ...CPP_STREAMS, ...CPP_NEGATIVE];
const headers = fs.readdirSync(HEADERS_DIR).sort();
const cell = (s) => String(s || "").replace(/\|/g, "\\|").replace(/\n/g, " ");
const count = (st) => ALL_CPP.filter((t) => t.status === st).length;

let md = `# \`wasmicc++\` C++ Support (experimental)\n\n`;
md += `Generated from the C++ feature and corpus suites (\`tests/feature_corpus_cpp.mjs\`, \`tests/cpp_corpus_*.mjs\`). `;
md += `Each check compiles a program with \`wasmicc++\` and with \`zig c++\` and compares the output (\`tests/feature_tests.mjs\`). `;
md += `"supported" means the outputs match; "limitation" means it is known not to work.\n\n`;
md += `C++ support is experimental: ${count("supported")} supported, ${count("limitation")} limitations, `;
md += `${count("reject")} must be rejected. ${headers.length} headers are embedded from \`lang/cpp/headers/\`.\n`;

const areas = [...new Set(ALL_CPP.map((t) => t.area))];
for (const area of areas) {
    md += `\n## ${area}\n\n| Check | Stage | Status | Note |\n| --- | --- | --- | --- |\n`;
    const rows = ALL_CPP.filter((x) => x.area === area).sort((a, b) => (a.stage || 99) - (b.stage || 99));
    for (const t of rows) {
        md += `| ${cell(t.title)} (\`${t.id}\`) | ${t.stage ?? "-"} | ${t.status} | ${cell(t.note)} |\n`;
    }
}

md += `\n## Not planned\n\n`;
md += `- Exceptions (\`try\` / \`catch\` / \`throw\`, \`-fexceptions\`): rejected; the library traps instead of throwing.\n`;
md += `- RTTI (\`dynamic_cast\` / \`typeid\`): rejected.\n`;

fs.mkdirSync(path.dirname(OUT_MD), { recursive: true });
fs.writeFileSync(OUT_MD, md, "utf8");
console.log(`Wrote ${OUT_MD}`);
