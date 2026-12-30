// Writes build/dist/cpp_limitations.md, the table of every C++ check; the docs site shows it as a page.
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { CPP_FEATURES } from "../tests/features/corpus/feature_corpus_cpp.mjs";
import { CPP_NEGATIVE } from "../tests/features/corpus/cpp_corpus_negative.mjs";
import { CPP_TUTORIAL } from "../tests/features/corpus/cpp_corpus_tutorial.mjs";
import { CPP_EXAMPLES } from "../tests/features/corpus/cpp_corpus_examples.mjs";
import { CPP_DSA } from "../tests/features/corpus/cpp_corpus_dsa.mjs";
import { CPP_NUMERIC } from "../tests/features/corpus/cpp_corpus_numeric.mjs";
import { CPP_STREAMS } from "../tests/features/corpus/cpp_corpus_streams.mjs";
import { CPP_SUITES } from "../tests/features/corpus/cpp_corpus_suites.mjs";
import { ROOT } from "./paths.mjs";

const HEADERS_DIR = path.join(ROOT, "lang", "cpp", "headers");
const OUT_MD = path.join(ROOT, "build", "dist", "cpp_limitations.md");
const ALL_CPP = [...CPP_FEATURES, ...CPP_TUTORIAL, ...CPP_EXAMPLES, ...CPP_DSA, ...CPP_NUMERIC, ...CPP_STREAMS, ...CPP_SUITES, ...CPP_NEGATIVE];

const cell = (s) => String(s || "").replace(/\|/g, "\\|").replace(/\n/g, " ");
const count = (st) => ALL_CPP.filter((t) => t.status === st).length;

/** The table as Markdown, one part per area; level is the "#"s of its title. */
export function cppChecks(level = "#") {
    const headers = fs.readdirSync(HEADERS_DIR);
    let md = `${level} C++ checks\n\n`;
    md += `Each check compiles a program with \`wasmicc++\` and with \`zig c++\` and compares the output (\`tests/features/feature_tests.mjs\`). `;
    md += `"supported" means the outputs match; "limitation" means it is known not to work; "reject" means it must give an error.\n\n`;
    md += `${count("supported")} supported, ${count("limitation")} limitations, ${count("reject")} must be rejected. `;
    md += `${headers.length} headers are embedded from \`lang/cpp/headers/\`.\n`;

    for (const area of new Set(ALL_CPP.map((t) => t.area))) {
        md += `\n${level}# ${area}\n\n| Check | Status | Note |\n| --- | --- | --- |\n`;
        const rows = ALL_CPP.filter((x) => x.area === area).sort((a, b) => (a.stage || 99) - (b.stage || 99));
        for (const t of rows) md += `| ${cell(t.title)} (\`${t.id}\`) | ${t.status} | ${cell(t.note)} |\n`;
    }

    md += `\n${level}# Not supported\n\n`;
    md += `- Exceptions (\`try\` / \`catch\` / \`throw\`, \`-fexceptions\`): rejected; the library stops the program instead of throwing.\n`;
    md += `- RTTI (\`dynamic_cast\` / \`typeid\`): rejected.\n`;
    md += `- Multiple and virtual inheritance: rejected.\n`;
    return md;
}

if (import.meta.url === pathToFileURL(process.argv[1] || "").href) {
    fs.mkdirSync(path.dirname(OUT_MD), { recursive: true });
    fs.writeFileSync(OUT_MD, cppChecks(), "utf8");
    console.log(`Wrote ${OUT_MD}`);
}
