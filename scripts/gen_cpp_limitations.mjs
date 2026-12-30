// Writes build/dist/cpp_limitations.md, the table of every C++ check, and makes the docs site's shorter page of them.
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

/** The areas of the site's page; areas with the same title are one list. */
const PAGE_AREAS = {
    "C++ language": "Language", "C++ standard library": "Standard library",
    "C++ tutorial (T series)": "Tutorial programs", "C++ tutorial corpus (T series)": "Tutorial programs",
    "C++ examples (E series)": "Example programs", "C++ example corpus (E series)": "Example programs",
    "C++ data structures and algorithms (D series)": "Data structures and algorithms",
    "C++ numerical methods (N series)": "Numerical methods",
};

/** The site's page: the names of the checks that pass, any that do not work, and what is not supported. */
export function cppChecksPage(level = "#") {
    let md = `${level} C++ checks\n\nThese programs print the same output with \`wasmicc++\` as with Clang.\n`;
    const list = (title, checks) => { md += `\n${level}# ${title}\n\n<!-- checks -->\n${checks.map((t) => `- ${cell(t.title.replace(/^[TEDN]\d+: /, ""))}`).join("\n")}\n`; };
    const areas = new Map();
    for (const t of ALL_CPP.filter((x) => x.status === "supported")) {
        const title = PAGE_AREAS[t.area];
        if (!title) throw new Error(`the area "${t.area}" has no title for the site`);
        areas.set(title, [...(areas.get(title) || []), t]);
    }
    for (const [title, checks] of areas) list(title, checks);
    const broken = ALL_CPP.filter((x) => x.status === "limitation");
    if (broken.length) list("Does not work yet", broken);
    return `${md}\n${level}# Not supported\n\nExceptions, RTTI, multiple or virtual inheritance, and C++20. [C++ support](#5-c-support) has the whole list.\n`;
}

if (import.meta.url === pathToFileURL(process.argv[1] || "").href) {
    fs.mkdirSync(path.dirname(OUT_MD), { recursive: true });
    fs.writeFileSync(OUT_MD, cppChecks(), "utf8");
    console.log(`Wrote ${OUT_MD}`);
}
