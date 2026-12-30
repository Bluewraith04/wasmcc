// Which files of a project are C and C++, by the same endings as the command line.
const CPP_SOURCE = /\.(cpp|cc|cxx|C)$/;
const CPP_HEADER = /\.(hpp|hh|hxx)$/;

export const isCppSource = (path) => CPP_SOURCE.test(path);
export const isSource = (path) => path.endsWith(".c") || isCppSource(path);
export const isHeader = (path) => path.endsWith(".h") || CPP_HEADER.test(path);
/** True for files the editor colours as C++; a .h file counts as C. */
export const isCpp = (path) => isCppSource(path) || CPP_HEADER.test(path);

/** The language a project needs: "c++" if it has a C++ file or a C++ flag, else "c". */
export function projectLanguage(paths, flags) {
    const asksForCpp = flags.some((f, i) => /^-std=(c|gnu)\+\+/.test(f) || f === "-xc++" || (f === "-x" && flags[i + 1] === "c++"));
    return asksForCpp || paths.some(isCppSource) ? "c++" : "c";
}

/** The file to show first: main.c or main.cpp, else the first source file, else the first file. */
export function mainFile(paths) {
    return paths.find((p) => /(^|\/)main\.[^/]+$/.test(p) && isSource(p)) || paths.find(isSource) || paths[0];
}

/** A new project: its one file and its flags. */
export const STARTERS = {
    "c": { flags: "-std=c17", files: { "main.c": '#include <stdio.h>\n\nint main(void) {\n    puts("hello, world");\n    return 0;\n}\n' } },
    "c++": { flags: "-std=c++17", files: { "main.cpp": '#include <iostream>\n\nint main() {\n    std::cout << "hello, world\\n";\n}\n' } },
};
