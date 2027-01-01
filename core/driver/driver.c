#include "driver/driver.h"
#include "wasm_emit/wasm_emit.h"
#include "wasm_link/wasm_link.h"
#include "wasm_link/wasm_obj.h"

#include <string.h>

static void wasmcc_write_str(const wasmcc_host *host, int is_error, const char *s)
{
    if (host != NULL && host->write != NULL && s != NULL) {
        host->write(host->user_data, is_error, s, strlen(s));
    }
}

static int wasmcc_has_ext(const char *path, const char *ext)
{
    size_t plen = strlen(path);
    size_t elen = strlen(ext);
    if (plen < elen) {
        return 0;
    }
    return strcmp(path + plen - elen, ext) == 0;
}

static const wasmcc_frontend *wasmcc_find_frontend_for_file(
    const wasmcc_frontend *const *frontends,
    size_t frontend_count,
    const char *path,
    const char *forced_lang
)
{
    size_t i;
    size_t j;
    if (forced_lang != NULL && strcmp(forced_lang, "none") != 0) {
        for (i = 0u; i < frontend_count; ++i) {
            if (frontends[i] != NULL && frontends[i]->name != NULL &&
                strcmp(frontends[i]->name, forced_lang) == 0) {
                return frontends[i];
            }
        }
    }
    for (i = 0u; i < frontend_count; ++i) {
        const wasmcc_frontend *fe = frontends[i];
        if (fe == NULL || fe->extensions == NULL) continue;
        for (j = 0u; j < fe->extension_count; ++j) {
            if (wasmcc_has_ext(path, fe->extensions[j])) {
                return fe;
            }
        }
    }
    return NULL;
}

static int wasmcc_is_cpp_ext(const char *path)
{
    return wasmcc_has_ext(path, ".cpp") ||
           wasmcc_has_ext(path, ".cc") ||
           wasmcc_has_ext(path, ".cxx") ||
           wasmcc_has_ext(path, ".C");
}

static const char *wasmcc_default_obj_name(wasmcc_arena *arena, const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *base = path;
    const char *dot;
    size_t stem_len;
    char *out;

    if (slash != NULL && (bslash == NULL || slash > bslash)) base = slash + 1;
    else if (bslash != NULL) base = bslash + 1;

    dot = strrchr(base, '.');
    stem_len = dot != NULL ? (size_t)(dot - base) : strlen(base);
    out = (char *)wasmcc_arena_alloc(arena, stem_len + 3u);
    if (out == NULL) return "a.o";
    memcpy(out, base, stem_len);
    out[stem_len] = '.';
    out[stem_len + 1u] = 'o';
    out[stem_len + 2u] = '\0';
    return out;
}

static const char *wasmcc_join_path(wasmcc_arena *arena, const char *dir, const char *file)
{
    size_t dlen = strlen(dir);
    size_t flen = strlen(file);
    int need_sep = (dlen > 0u && dir[dlen - 1u] != '/' && dir[dlen - 1u] != '\\');
    char *out = (char *)wasmcc_arena_alloc(arena, dlen + flen + (need_sep ? 2u : 1u));
    if (out == NULL) return NULL;
    memcpy(out, dir, dlen);
    if (need_sep) {
        out[dlen] = '/';
        memcpy(out + dlen + 1u, file, flen + 1u);
    } else {
        memcpy(out + dlen, file, flen + 1u);
    }
    return out;
}

static void wasmcc_emit_structured_diags(
    const wasmcc_host *host,
    const wasmcc_source_mgr *src,
    const wasmcc_diag_list *diags
)
{
    size_t i;
    size_t count;
    if (host == NULL || host->on_diag == NULL || diags == NULL) {
        return;
    }
    count = wasmcc_diag_count(diags);
    for (i = 0u; i < count; ++i) {
        const wasmcc_diag *d = wasmcc_diag_get(diags, i);
        wasmcc_loc loc;
        if (d == NULL) continue;
        loc = wasmcc_source_locate(src, d->span);
        host->on_diag(
            host->user_data,
            (int)d->severity,
            loc.filename != NULL ? loc.filename : "<unknown>",
            loc.line,
            loc.col,
            d->span.length,
            d->message != NULL ? d->message : "",
            d->fix
        );
    }
}

/* The files to link, in order. */
typedef struct wasmcc_link_list {
    wasmcc_link_input *items;
    size_t count;
    size_t cap;
} wasmcc_link_list;

static void wasmcc_add_link(
    wasmcc_arena *arena, wasmcc_link_list *links, const char *path, wasmcc_ir_module *mod, int is_library)
{
    wasmcc_link_input *in;
    links->items = (wasmcc_link_input *)wasmcc_arena_grow(
        arena, links->items, links->count, &links->cap, sizeof(wasmcc_link_input), 32u);
    in = &links->items[links->count++];
    in->filename = path;
    in->mod = mod;
    in->is_library = is_library;
}

static int wasmcc_load_obj_file(
    wasmcc_arena *arena,
    const wasmcc_host *host,
    const char *path,
    wasmcc_link_list *links
)
{
    const char *obj_data = NULL;
    size_t obj_len = 0u;
    wasmcc_ir_module *obj_mod;
    const char *obj_err = NULL;

    if (host == NULL || host->read_file == NULL ||
        host->read_file(host->user_data, path, &obj_data, &obj_len) != 0) {
        return -1;
    }
    obj_mod = (wasmcc_ir_module *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_ir_module));
    if (obj_mod == NULL ||
        !wasmcc_obj_read(arena, (const uint8_t *)obj_data, obj_len, obj_mod, &obj_err)) {
        wasmcc_write_str(host, 1, "wasmcc: error: ");
        wasmcc_write_str(host, 1, path);
        wasmcc_write_str(host, 1, ": ");
        wasmcc_write_str(host, 1, obj_err != NULL ? obj_err : "invalid object file");
        wasmcc_write_str(host, 1, "\n");
        return -2;
    }
    wasmcc_add_link(arena, links, path, obj_mod, 1);
    return 0;
}

static int wasmcc_try_lib_index(
    wasmcc_arena *arena,
    const wasmcc_host *host,
    const char *lib_dir,
    const char *lname,
    wasmcc_link_list *links
)
{
    const char *idx_path = wasmcc_join_path(arena, lib_dir, "index");
    const char *idx_data = NULL;
    size_t idx_len = 0u;
    size_t lname_len = strlen(lname);
    size_t pos = 0u;

    if (idx_path == NULL || host == NULL || host->read_file == NULL ||
        host->read_file(host->user_data, idx_path, &idx_data, &idx_len) != 0) {
        return 0;
    }
    while (pos < idx_len) {
        size_t line_start = pos;
        size_t line_end;
        size_t p;
        while (pos < idx_len && idx_data[pos] != '\n') pos++;
        line_end = pos;
        if (pos < idx_len && idx_data[pos] == '\n') pos++;
        while (line_start < line_end &&
               (idx_data[line_start] == ' ' || idx_data[line_start] == '\t' || idx_data[line_start] == '\r')) {
            line_start++;
        }
        if (line_start >= line_end || idx_data[line_start] == '#') continue;
        if (line_end - line_start > lname_len &&
            memcmp(idx_data + line_start, lname, lname_len) == 0 &&
            idx_data[line_start + lname_len] == ':') {
            p = line_start + lname_len + 1u;
            while (p < line_end) {
                size_t tok_start;
                size_t tok_len;
                char *entry;
                const char *cand;
                int rc;
                while (p < line_end && (idx_data[p] == ' ' || idx_data[p] == '\t' || idx_data[p] == '\r')) p++;
                if (p >= line_end) break;
                tok_start = p;
                while (p < line_end && idx_data[p] != ' ' && idx_data[p] != '\t' && idx_data[p] != '\r') p++;
                tok_len = p - tok_start;
                if (tok_len == 0u) continue;
                entry = wasmcc_arena_strndup(arena, idx_data + tok_start, tok_len);
                if (entry == NULL) return -1;
                cand = (entry[0] == '/') ? entry : wasmcc_join_path(arena, lib_dir, entry);
                if (cand == NULL) return -1;
                rc = wasmcc_load_obj_file(arena, host, cand, links);
                if (rc != 0) {
                    if (rc == -1) {
                        wasmcc_write_str(host, 1, "wasmcc: error: cannot read object file '");
                        wasmcc_write_str(host, 1, cand);
                        wasmcc_write_str(host, 1, "'\n");
                    }
                    return -1;
                }
            }
            return 1;
        }
    }
    return 0;
}

/** Map a -std= value (including GCC aliases) to the name the frontends know; NULL if unknown. */
static const char *wasmcc_canonical_std(const char *s)
{
    static const char *const map[][2] = {
        { "c99", "c99" }, { "c9x", "c99" }, { "iso9899:1999", "c99" }, { "iso9899:199x", "c99" },
        { "gnu99", "gnu99" }, { "gnu9x", "gnu99" },
        { "c11", "c11" }, { "c1x", "c11" }, { "iso9899:2011", "c11" },
        { "gnu11", "gnu11" }, { "gnu1x", "gnu11" },
        { "c17", "c17" }, { "c18", "c17" }, { "iso9899:2017", "c17" }, { "iso9899:2018", "c17" },
        { "gnu17", "gnu17" }, { "gnu18", "gnu17" },
        { "c23", "c23" }, { "c2x", "c23" }, { "iso9899:2024", "c23" },
        { "gnu23", "gnu23" }, { "gnu2x", "gnu23" },
        { "c++98", "c++98" }, { "c++03", "c++03" }, { "c++11", "c++11" }, { "c++0x", "c++11" },
        { "c++14", "c++14" }, { "c++1y", "c++14" }, { "c++17", "c++17" }, { "c++1z", "c++17" },
        { "gnu++98", "c++98" }, { "gnu++03", "c++03" }, { "gnu++11", "c++11" }, { "gnu++0x", "c++11" },
        { "gnu++14", "c++14" }, { "gnu++1y", "c++14" }, { "gnu++17", "c++17" }, { "gnu++1z", "c++17" }
    };
    size_t k;
    for (k = 0u; k < sizeof(map) / sizeof(map[0]); ++k) {
        if (strcmp(s, map[k][0]) == 0) return map[k][1];
    }
    return NULL;
}

/** GCC/Clang flags that have no effect on wasm32 output (or match wasmcc's fixed behaviour). */
static int wasmcc_is_ignored_flag(const char *arg)
{
    static const char *const exact[] = {
        "-w", "-pedantic", "-pedantic-errors", "-Wpedantic", "-pipe", "-ffreestanding", "-fhosted",
        "-fno-builtin", "-fbuiltin", "-fPIC", "-fpic", "-fPIE", "-fpie", "-fno-pic", "-fno-pie", "-no-pie",
        "-fno-common", "-fcommon", "-fno-strict-aliasing", "-fstrict-aliasing", "-fwrapv",
        "-fno-exceptions", "-fno-cxx-exceptions", "-fno-rtti", "-frtti", "-fsigned-char",
        "-fno-omit-frame-pointer", "-fomit-frame-pointer", "-ffunction-sections", "-fdata-sections",
        "-fno-asynchronous-unwind-tables", "-fno-unwind-tables", "-fno-stack-protector",
        "-fstack-protector", "-fstack-protector-strong", "-fstack-protector-all", "-fno-plt",
        "-fno-ident", "-ffast-math", "-fno-fast-math", "-fno-math-errno", "-fmath-errno",
        "-fcolor-diagnostics", "-fno-color-diagnostics", "-fdiagnostics-color", "-fno-diagnostics-color",
        "-fno-delete-null-pointer-checks", "-fno-strict-overflow", "-fno-inline", "-finline-functions",
        "-fvisibility-inlines-hidden", "-fno-semantic-interposition", "-fno-threadsafe-statics",
        "-nostartfiles", "-static", "-shared-libgcc", "-static-libgcc", "-pthread", "-mbulk-memory",
        "-mno-bulk-memory", "-msign-ext", "-mno-sign-ext", "-mnontrapping-fptoint",
        "-mno-nontrapping-fptoint", "-mmutable-globals", "-mmultivalue", "-mno-multivalue",
        "-mreference-types", "-mno-reference-types", "-mno-exception-handling"
    };
    static const char *const prefix[] = {
        "-W", "-O", "-mcpu=", "-march=", "-mtune=", "-fvisibility=", "-fdiagnostics-color=",
        "-fmessage-length=", "-fdebug-prefix-map=", "-ffile-prefix-map=", "-fmacro-prefix-map=",
        "-fno-sanitize", "-fsanitize-trap", "-ftemplate-depth=", "-fconstexpr-depth="
    };
    size_t k;
    for (k = 0u; k < sizeof(exact) / sizeof(exact[0]); ++k) {
        if (strcmp(arg, exact[k]) == 0) return 1;
    }
    for (k = 0u; k < sizeof(prefix) / sizeof(prefix[0]); ++k) {
        if (strncmp(arg, prefix[k], strlen(prefix[k])) == 0) return 1;
    }
    return 0;
}

/** Reads the N of "stack-size=N", decimal or 0x...; 0 when it is not a multiple of 16 from 16 to 1 GB. */
static uint32_t wasmcc_read_stack_size(const char *text)
{
    const uint32_t most = 1024u * 1024u * 1024u;
    const uint32_t base = text[0] == '0' && (text[1] == 'x' || text[1] == 'X') ? 16u : 10u;
    uint32_t n = 0u;
    if (base == 16u) text += 2;
    for (; *text != '\0' && *text != ','; ++text) {
        const char c = (char)(*text | 0x20);
        uint32_t digit = 16u;
        if (*text >= '0' && *text <= '9') digit = (uint32_t)(*text - '0');
        else if (c >= 'a' && c <= 'f') digit = (uint32_t)(c - 'a') + 10u;
        if (digit >= base || n > most / base) return 0u;
        n = n * base + digit;
    }
    return n <= most && n % 16u == 0u ? n : 0u;
}

/** Path with its extension replaced (or appended) by ext. */
static const char *wasmcc_replace_ext(wasmcc_arena *arena, const char *path, const char *ext)
{
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *base = slash > bslash ? slash : bslash;
    const char *dot = strrchr(path, '.');
    size_t stem = (dot != NULL && (base == NULL || dot > base)) ? (size_t)(dot - path) : strlen(path);
    size_t elen = strlen(ext);
    char *out = (char *)wasmcc_arena_alloc(arena, stem + elen + 1u);
    if (out == NULL) return NULL;
    memcpy(out, path, stem);
    memcpy(out + stem, ext, elen + 1u);
    return out;
}

/** Build "target: deps" Make rules for files [first, last) of the source manager. */
static int wasmcc_write_deps(
    wasmcc_arena *arena,
    const wasmcc_host *host,
    const wasmcc_source_mgr *src,
    size_t first,
    size_t last,
    const char *target,
    const char *dep_path,
    int user_only,
    int phony,
    const char *sysroot
)
{
    size_t cap = 256u, len = 0u, f, pass;
    char *buf = (char *)wasmcc_arena_alloc(arena, cap);
    if (buf == NULL) return 0;
    for (pass = 0u; pass < 2u; ++pass) {
        size_t written = 0u;
        if (pass == 1u && !phony) break;
        for (f = first; f < last; ++f) {
            const char *name = src->files[f].filename;
            const char *parts[4];
            size_t np = 0u, p;
            if (name == NULL || name[0] == '<') continue;
            if (strchr(name, '/') == NULL && strchr(name, '\\') == NULL && f != first) continue; /* embedded */
            if (user_only && f != first && sysroot != NULL && strncmp(name, sysroot, strlen(sysroot)) == 0) continue;
            if (pass == 0u) {
                if (written == 0u) { parts[np++] = target; parts[np++] = ":"; }
                parts[np++] = " ";
                parts[np++] = name;
            } else {
                if (f == first) continue;
                parts[np++] = "\n";
                parts[np++] = name;
                parts[np++] = ":\n";
            }
            for (p = 0u; p < np; ++p) {
                size_t pl = strlen(parts[p]);
                if (len + pl + 2u > cap) {
                    size_t nc = cap * 2u;
                    char *nb;
                    while (nc < len + pl + 2u) nc *= 2u;
                    nb = (char *)wasmcc_arena_alloc(arena, nc);
                    if (nb == NULL) return 0;
                    memcpy(nb, buf, len);
                    buf = nb;
                    cap = nc;
                }
                memcpy(buf + len, parts[p], pl);
                len += pl;
            }
            written++;
        }
        if (pass == 0u) buf[len++] = '\n';
    }
    if (dep_path == NULL) {
        if (host != NULL && host->write != NULL) host->write(host->user_data, 0, buf, len);
        return 1;
    }
    return host != NULL && host->write_file != NULL &&
           host->write_file(host->user_data, dep_path, (const uint8_t *)buf, len) == 0;
}

int wasmcc_driver_run(
    const wasmcc_host *host,
    const wasmcc_frontend *const *frontends,
    size_t frontend_count,
    int argc,
    const char *const *argv
)
{
    /* Each list has room for every argument and two defaults. */
    const size_t most = (argc > 0 ? (size_t)argc : 0u) + 2u;
    const char **inputs, **input_langs, **lib_names, **lib_dirs, **inc_dirs;
    size_t input_count = 0u;
    size_t lib_count = 0u;
    size_t lib_dir_count = 0u;
    size_t inc_count = 0u;

    const char *output_path = NULL;
    const char *sysroot = NULL;
    const char *std_name = NULL;
    const char *cur_lang = NULL;
    int preprocess_only = 0;
    int compile_only = 0;
    int debug_info = 0;
    int trap_signed_overflow = 0;
    int simd128 = 0;
    uint32_t max_errors = 0u;
    uint32_t stack_size = 0u; /* 0 is the usual size */
    uint32_t max_steps = WASMCC_DIAG_DEFAULT_MAX_STEPS;
    int verbose = 0;
    int dump_macros = 0;
    int syntax_only = 0;
    int no_default_libs = 0;
    int deps_mode = 0;      /* 1 = -MD/-M (all headers), 2 = -MMD/-MM (user headers) */
    int deps_only = 0;      /* -M/-MM: print dependencies instead of compiling */
    int deps_phony = 0;
    const char *deps_file = NULL;
    const char *deps_target = NULL;
    int *pre_kind;          /* 0 = -D, 1 = -U, 2 = -include */
    const char **pre_text;
    size_t pre_count = 0u;
    const char *prelude = NULL;
    size_t first_implicit_lib = 0u;
    int any_cpp = 0;
    int has_cpp = wasmcc_find_frontend_for_file(frontends, frontend_count, "x.cpp", NULL) != NULL;
    int i;

    wasmcc_arena arena;
    wasmcc_loader loader;
    wasmcc_source_mgr src;
    wasmcc_diag_list diags;
    wasmcc_link_list links = {NULL, 0u, 0u};

    if (argc <= 1 || argv == NULL) {
        wasmcc_write_str(host, 1, "wasmcc: error: no input files\n");
        return 1;
    }

    wasmcc_arena_init(&arena, 0u);
    inputs = (const char **)wasmcc_arena_alloc(&arena, 6u * most * sizeof(const char *));
    input_langs = inputs + most;
    lib_names = input_langs + most;
    lib_dirs = lib_names + most;
    inc_dirs = lib_dirs + most;
    pre_text = inc_dirs + most;
    pre_kind = (int *)wasmcc_arena_alloc(&arena, most * sizeof(int));

    for (i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "--version") == 0) {
            wasmcc_write_str(host, 0, has_cpp
                ? "wasmcc++ " WASMCC_VERSION_STRING "\n"
                : "wasmcc " WASMCC_VERSION_STRING "\n");
            wasmcc_arena_destroy(&arena);
            return 0;
        }
        if (strcmp(arg, "-v") == 0) {
            /* GCC: print the version and keep going. */
            wasmcc_write_str(host, 1, has_cpp
                ? "wasmcc++ version " WASMCC_VERSION_STRING " (target wasm32)\n"
                : "wasmcc version " WASMCC_VERSION_STRING " (target wasm32)\n");
            verbose = 1;
            continue;
        }
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            wasmcc_write_str(host, 0, has_cpp
                ? "usage: wasmcc++ [options] file...\n"
                : "usage: wasmcc [options] file...\n");
            wasmcc_arena_destroy(&arena);
            return 0;
        }
        if (strncmp(arg, "-Wl,", 4) == 0 || (strcmp(arg, "-z") == 0 && i + 1 < argc)) {
            const char *text = arg[1] == 'z' ? argv[i + 1] : arg;
            const char *size = strstr(text, "stack-size=");
            if (size != NULL) {
                stack_size = wasmcc_read_stack_size(size + 11);
                if (stack_size == 0u) {
                    wasmcc_write_str(host, 1, "wasmcc: error: the stack size must be a multiple of 16, at most 1073741824: '");
                    wasmcc_write_str(host, 1, size);
                    wasmcc_write_str(host, 1, "'\n");
                    wasmcc_arena_destroy(&arena);
                    return 1;
                }
                if (arg[1] == 'z') ++i;
                continue;
            }
        }
        if (strcmp(arg, "-E") == 0) {
            preprocess_only = 1;
            continue;
        }
        if (strcmp(arg, "-dM") == 0) {
            dump_macros = 1;
            continue;
        }
        if (strcmp(arg, "-c") == 0) {
            compile_only = 1;
            continue;
        }
        if (strcmp(arg, "-fsyntax-only") == 0) {
            syntax_only = 1;
            continue;
        }
        if (strcmp(arg, "-g") == 0 || (arg[1] == 'g' && arg[2] >= '0' && arg[2] <= '3' && arg[3] == '\0')) {
            debug_info = arg[2] != '0';
            continue;
        }
        if (strcmp(arg, "-o") == 0 && i + 1 < argc) {
            output_path = argv[++i];
            continue;
        }
        if (strncmp(arg, "-o", 2) == 0 && arg[2] != '\0') {
            output_path = arg + 2;
            continue;
        }
        if (strncmp(arg, "-I", 2) == 0 || strcmp(arg, "-isystem") == 0 ||
            strcmp(arg, "-iquote") == 0 || strcmp(arg, "-idirafter") == 0) {
            /* -iquote/-isystem/-idirafter all join the one search list (quote dirs are searched for <> too). */
            const char *dir = (arg[1] == 'I' && arg[2] != '\0') ? arg + 2 : (i + 1 < argc ? argv[++i] : NULL);
            if (dir != NULL) inc_dirs[inc_count++] = dir;
            continue;
        }
        if (strncmp(arg, "-D", 2) == 0 || strncmp(arg, "-U", 2) == 0 || strcmp(arg, "-include") == 0) {
            int kind = arg[1] == 'D' ? 0 : (arg[1] == 'U' ? 1 : 2);
            const char *val = (kind < 2 && arg[2] != '\0') ? arg + 2 : (i + 1 < argc ? argv[++i] : NULL);
            if (val != NULL) {
                pre_kind[pre_count] = kind;
                pre_text[pre_count] = val;
                pre_count++;
            }
            continue;
        }
        if (strncmp(arg, "-L", 2) == 0) {
            const char *dir = arg[2] != '\0' ? arg + 2 : (i + 1 < argc ? argv[++i] : NULL);
            if (dir != NULL) lib_dirs[lib_dir_count++] = dir;
            continue;
        }
        if (strncmp(arg, "-l", 2) == 0) {
            const char *lib = arg[2] != '\0' ? arg + 2 : (i + 1 < argc ? argv[++i] : NULL);
            size_t k;
            int dup = 0;
            /* libm, libpthread, libdl and librt live inside libc here. */
            if (lib != NULL && (strcmp(lib, "m") == 0 || strcmp(lib, "pthread") == 0 ||
                                strcmp(lib, "dl") == 0 || strcmp(lib, "rt") == 0)) {
                lib = "c";
            }
            for (k = 0u; lib != NULL && k < lib_count; ++k) if (strcmp(lib_names[k], lib) == 0) dup = 1;
            if (lib != NULL && !dup) lib_names[lib_count++] = lib;
            continue;
        }
        if (strcmp(arg, "-nostdlib") == 0 || strcmp(arg, "-nodefaultlibs") == 0 ||
            strcmp(arg, "-nolibc") == 0) {
            no_default_libs = 1;
            continue;
        }
        if (strcmp(arg, "-x") == 0 || strncmp(arg, "-x", 2) == 0) {
            const char *lang = arg[2] != '\0' ? arg + 2 : (i + 1 < argc ? argv[++i] : NULL);
            cur_lang = (lang != NULL && strcmp(lang, "none") == 0) ? NULL : lang;
            continue;
        }
        if (strncmp(arg, "-std=", 5) == 0) {
            std_name = wasmcc_canonical_std(arg + 5);
            if (std_name == NULL) {
                const char *newer = strstr(arg, "++2");
                wasmcc_write_str(host, 1, newer != NULL ? "wasmcc: error: '" : "wasmcc: error: unknown language standard '");
                wasmcc_write_str(host, 1, arg + 5);
                wasmcc_write_str(host, 1, newer != NULL ? "' is newer than C++17, the newest that wasmcc++ compiles\n" : "'\n");
                wasmcc_arena_destroy(&arena);
                return 1;
            }
            continue;
        }
        if (strcmp(arg, "-MD") == 0 || strcmp(arg, "-MMD") == 0) {
            deps_mode = arg[2] == 'M' ? 2 : 1;
            continue;
        }
        if (strcmp(arg, "-M") == 0 || strcmp(arg, "-MM") == 0) {
            deps_mode = arg[2] == 'M' ? 2 : 1;
            deps_only = 1;
            continue;
        }
        if (strcmp(arg, "-MP") == 0) {
            deps_phony = 1;
            continue;
        }
        if ((strcmp(arg, "-MF") == 0 || strcmp(arg, "-MT") == 0 || strcmp(arg, "-MQ") == 0) && i + 1 < argc) {
            if (arg[2] == 'F') deps_file = argv[++i];
            else deps_target = argv[++i];
            continue;
        }
        if (strncmp(arg, "--target=", 9) == 0 || (strcmp(arg, "-target") == 0 && i + 1 < argc)) {
            const char *t = arg[1] == '-' ? arg + 9 : argv[++i];
            if (strncmp(t, "wasm32", 6) != 0) {
                wasmcc_write_str(host, 1, "wasmcc: error: unsupported target '");
                wasmcc_write_str(host, 1, t);
                wasmcc_write_str(host, 1, "'; wasmcc only targets wasm32\n");
                wasmcc_arena_destroy(&arena);
                return 1;
            }
            continue;
        }
        if (strcmp(arg, "-fexceptions") == 0 || strcmp(arg, "-fcxx-exceptions") == 0) {
            wasmcc_write_str(host, 1, "wasmcc: error: exceptions are not supported (");
            wasmcc_write_str(host, 1, arg);
            wasmcc_write_str(host, 1, "); build without them\n");
            wasmcc_arena_destroy(&arena);
            return 1;
        }
        if (wasmcc_is_ignored_flag(arg)) {
            continue;
        }
        if (strncmp(arg, "--sysroot=", 10) == 0) {
            sysroot = arg + 10;
            continue;
        }
        if (strcmp(arg, "--sysroot") == 0 && i + 1 < argc) {
            sysroot = argv[++i];
            continue;
        }
        if (strcmp(arg, "-ftrapv") == 0 ||
            strcmp(arg, "-fsanitize=signed-integer-overflow") == 0) {
            trap_signed_overflow = 1;
            continue;
        }
        if (strcmp(arg, "-msimd128") == 0) {
            simd128 = 1;
            continue;
        }
        if (strcmp(arg, "-mno-simd128") == 0) {
            simd128 = 0;
            continue;
        }
        if (strncmp(arg, "-ferror-limit=", 14) == 0 || strncmp(arg, "-fmax-errors=", 13) == 0) {
            const char *val = strchr(arg, '=') + 1;
            uint32_t n = 0u;
            while (*val >= '0' && *val <= '9') {
                n = n * 10u + (uint32_t)(*val - '0');
                val++;
            }
            max_errors = (n > 0u) ? n : 1u;
            continue;
        }
        if (strncmp(arg, "-ftemplate-backtrace-limit=", 27) == 0) {
            const char *val = arg + 27;
            max_steps = 0u;
            while (*val >= '0' && *val <= '9') max_steps = max_steps * 10u + (uint32_t)(*val++ - '0');
            continue;
        }
        if (strncmp(arg, "-W", 2) == 0 || strncmp(arg, "-O", 2) == 0) {
            continue;
        }
        if (arg[0] == '-') {
            wasmcc_write_str(host, 1, "wasmcc: error: unknown option '");
            wasmcc_write_str(host, 1, arg);
            wasmcc_write_str(host, 1, "'\n");
            wasmcc_arena_destroy(&arena);
            return 1;
        }
        inputs[input_count] = arg;
        input_langs[input_count] = cur_lang;
        input_count++;
    }

    if (input_count == 0u) {
        wasmcc_arena_destroy(&arena);
        if (verbose) return 0;
        wasmcc_write_str(host, 1, "wasmcc: error: no input files\n");
        return 1;
    }
    if (dump_macros && !preprocess_only) {
        dump_macros = 0; /* GCC ignores -dM without -E */
    }
    if (deps_only) {
        preprocess_only = 1;
    }

    loader.read_file = host != NULL ? host->read_file : NULL;
    loader.user_data = host != NULL ? host->user_data : NULL;
    wasmcc_source_init(&src, &arena, &loader);
    wasmcc_diag_init(&diags, &arena, max_errors);
    diags.max_steps = max_steps;

    if (sysroot != NULL) {
        inc_dirs[inc_count++] = wasmcc_join_path(&arena, sysroot, "include");
        lib_dirs[lib_dir_count++] = wasmcc_join_path(&arena, sysroot, "lib");
    } else {
        inc_dirs[inc_count++] = "/wasmcc/include";
        lib_dirs[lib_dir_count++] = "/wasmcc/lib";
    }

    /* -D/-U/-include become #define/#undef/#include lines, applied in command-line order. */
    if (pre_count > 0u) {
        size_t total = 1u, k, pos = 0u;
        char *buf;
        for (k = 0u; k < pre_count; ++k) total += strlen(pre_text[k]) + 16u;
        buf = (char *)wasmcc_arena_alloc(&arena, total);
        if (buf != NULL) {
            for (k = 0u; k < pre_count; ++k) {
                const char *t = pre_text[k];
                const char *eq = strchr(t, '=');
                const char *head = pre_kind[k] == 0 ? "#define " : (pre_kind[k] == 1 ? "#undef " : "#include \"");
                size_t hl = strlen(head);
                memcpy(buf + pos, head, hl);
                pos += hl;
                if (pre_kind[k] == 0 && eq != NULL) {
                    memcpy(buf + pos, t, (size_t)(eq - t));
                    pos += (size_t)(eq - t);
                    buf[pos++] = ' ';
                    memcpy(buf + pos, eq + 1, strlen(eq + 1));
                    pos += strlen(eq + 1);
                } else {
                    memcpy(buf + pos, t, strlen(t));
                    pos += strlen(t);
                    if (pre_kind[k] == 0) { memcpy(buf + pos, " 1", 2u); pos += 2u; }
                    if (pre_kind[k] == 2) buf[pos++] = '"';
                }
                buf[pos++] = '\n';
            }
            buf[pos] = '\0';
            prelude = buf;
        }
    }

    /* Process each input file. */
    for (i = 0; i < (int)input_count; ++i) {
        const char *path = inputs[i];
        const char *forced = input_langs[i];
        int is_obj = (forced == NULL && wasmcc_has_ext(path, ".o"));

        if (is_obj) {
            const char *obj_data = NULL;
            size_t obj_len = 0u;
            wasmcc_ir_module *obj_mod;
            const char *obj_err = NULL;

            if (compile_only || preprocess_only) {
                continue;
            }
            if (host == NULL || host->read_file == NULL ||
                host->read_file(host->user_data, path, &obj_data, &obj_len) != 0) {
                wasmcc_write_str(host, 1, "wasmcc: error: cannot read object file '");
                wasmcc_write_str(host, 1, path);
                wasmcc_write_str(host, 1, "'\n");
                wasmcc_arena_destroy(&arena);
                return 1;
            }
            obj_mod = (wasmcc_ir_module *)wasmcc_arena_calloc(&arena, 1u, sizeof(wasmcc_ir_module));
            if (obj_mod == NULL ||
                !wasmcc_obj_read(&arena, (const uint8_t *)obj_data, obj_len, obj_mod, &obj_err)) {
                wasmcc_write_str(host, 1, "wasmcc: error: ");
                wasmcc_write_str(host, 1, path);
                wasmcc_write_str(host, 1, ": ");
                wasmcc_write_str(host, 1, obj_err != NULL ? obj_err : "invalid object file");
                wasmcc_write_str(host, 1, "\n");
                wasmcc_arena_destroy(&arena);
                return 1;
            }
            wasmcc_add_link(&arena, &links, path, obj_mod, 0);
        } else {
            const wasmcc_frontend *fe = wasmcc_find_frontend_for_file(
                frontends, frontend_count, path, forced);
            wasmcc_file_id fid;
            wasmcc_compile_req req;
            wasmcc_ir_module *ir_mod;
            size_t first_src_file;
            int ok;

            if (fe == NULL) {
                if (wasmcc_is_cpp_ext(path)) {
                    wasmcc_write_str(host, 1, "wasmcc: error: C++ is not included in this build; use wasmcc++\n");
                } else {
                    wasmcc_write_str(host, 1, "wasmcc: error: unrecognized file type\n");
                }
                wasmcc_arena_destroy(&arena);
                return 1;
            }

            if (strcmp(fe->name, "c") != 0) any_cpp = 1;
            fid = wasmcc_source_load(&src, path);
            if (fid == WASMCC_FILE_INVALID) {
                wasmcc_write_str(host, 1, "wasmcc: error: cannot read input file '");
                wasmcc_write_str(host, 1, path);
                wasmcc_write_str(host, 1, "'\n");
                wasmcc_arena_destroy(&arena);
                return 1;
            }

            memset(&req, 0, sizeof(req));
            req.arena = &arena;
            req.src = &src;
            req.diags = &diags;
            req.main_file = fid;
            req.include_dirs = inc_dirs;
            req.include_dir_count = inc_count;
            /* A C++ -std on a C file (or the reverse) is ignored, as GCC does with a warning. */
            req.std_name = (std_name != NULL &&
                            ((strstr(std_name, "++") != NULL) == (strcmp(fe->name, "c") != 0)))
                ? std_name : NULL;
            req.debug_info = debug_info;
            req.trap_signed_overflow = trap_signed_overflow;
            req.simd128 = simd128;
            req.preprocess_only = preprocess_only;
            req.dump_macros = dump_macros;
            req.prelude = prelude;
            req.write_fn = (host != NULL && !deps_only) ? host->write : NULL;
            req.write_user_data = host != NULL ? host->user_data : NULL;

            first_src_file = (size_t)(fid - 1u);
            ir_mod = (wasmcc_ir_module *)wasmcc_arena_calloc(&arena, 1u, sizeof(wasmcc_ir_module));
            ok = (ir_mod != NULL && fe->compile_to_ir != NULL)
                ? fe->compile_to_ir(&req, ir_mod) : 0;

            if (host != NULL && host->write != NULL) {
                wasmcc_diag_format_all(&src, &diags, host->write, host->user_data);
            }
            wasmcc_emit_structured_diags(host, &src, &diags);
            if (!ok || wasmcc_diag_error_count(&diags) > 0u) {
                wasmcc_arena_destroy(&arena);
                return 1;
            }

            if (deps_mode != 0) {
                /* Target: -MT, else the object (-c) or output name; file: -MF, else stdout (-M) or <out>.d. */
                const char *obj_name = (compile_only && output_path != NULL && input_count == 1u)
                    ? output_path : wasmcc_default_obj_name(&arena, path);
                const char *target = deps_target != NULL ? deps_target : obj_name;
                const char *dpath = deps_file;
                if (dpath == NULL && !deps_only) {
                    dpath = wasmcc_replace_ext(&arena,
                        (compile_only || output_path == NULL || input_count > 1u) ? obj_name : output_path, ".d");
                }
                if (!wasmcc_write_deps(&arena, host, &src, first_src_file, src.file_count, target, dpath,
                                        deps_mode == 2, deps_phony, sysroot)) {
                    wasmcc_write_str(host, 1, "wasmcc: error: failed to write dependency file\n");
                    wasmcc_arena_destroy(&arena);
                    return 1;
                }
            }
            if (preprocess_only || syntax_only) {
                continue;
            }
            if (compile_only) {
                uint8_t *obj_bytes = NULL;
                size_t obj_len = 0u;
                const char *out_o = (output_path != NULL && input_count == 1u)
                    ? output_path : wasmcc_default_obj_name(&arena, path);
                if (!wasmcc_obj_write(&arena, ir_mod, &obj_bytes, &obj_len) ||
                    host == NULL || host->write_file == NULL ||
                    host->write_file(host->user_data, out_o, obj_bytes, obj_len) != 0) {
                    wasmcc_write_str(host, 1, "wasmcc: error: failed to write object file\n");
                    wasmcc_arena_destroy(&arena);
                    return 1;
                }
            } else {
                wasmcc_add_link(&arena, &links, path, ir_mod, 0);
            }
        }
    }

    if (preprocess_only || compile_only || syntax_only) {
        wasmcc_arena_destroy(&arena);
        return 0;
    }

    /* Default libraries (GCC links libc, g++ also its C++ runtime); skipped quietly when absent. */
    first_implicit_lib = lib_count;
    if (!no_default_libs) {
        const char *defaults[2];
        size_t nd = 0u, k, j;
        if (any_cpp) defaults[nd++] = "stl_rt";
        defaults[nd++] = "c";
        for (k = 0u; k < nd; ++k) {
            int have = 0;
            for (j = 0u; j < lib_count; ++j) if (strcmp(lib_names[j], defaults[k]) == 0) have = 1;
            if (!have) lib_names[lib_count++] = defaults[k];
        }
    }

    /* Resolve -l<name> object files from -L / sysroot lib dirs (index first, then lib<name>.o / <name>.o). */
    for (i = 0; i < (int)lib_count; ++i) {
        const char *lname = lib_names[i];
        size_t d;
        int found = 0;
        for (d = 0u; d < lib_dir_count && !found; ++d) {
            int idx_rc = wasmcc_try_lib_index(&arena, host, lib_dirs[d], lname, &links);
            if (idx_rc < 0) {
                wasmcc_arena_destroy(&arena);
                return 1;
            }
            if (idx_rc > 0) {
                found = 1;
                break;
            }
            {
                size_t llen = strlen(lname);
                char *fname1 = (char *)wasmcc_arena_alloc(&arena, llen + 6u);
                const char *cand;
                int rc;
                if (fname1 == NULL) continue;
                memcpy(fname1, "lib", 3u);
                memcpy(fname1 + 3u, lname, llen);
                memcpy(fname1 + 3u + llen, ".o", 3u);
                cand = wasmcc_join_path(&arena, lib_dirs[d], fname1);
                if (cand != NULL) {
                    rc = wasmcc_load_obj_file(&arena, host, cand, &links);
                    if (rc == -2) {
                        wasmcc_arena_destroy(&arena);
                        return 1;
                    }
                    if (rc == 0) {
                        found = 1;
                        break;
                    }
                }
                memcpy(fname1, lname, llen);
                memcpy(fname1 + llen, ".o", 3u);
                cand = wasmcc_join_path(&arena, lib_dirs[d], fname1);
                if (cand != NULL) {
                    rc = wasmcc_load_obj_file(&arena, host, cand, &links);
                    if (rc == -2) {
                        wasmcc_arena_destroy(&arena);
                        return 1;
                    }
                    if (rc == 0) {
                        found = 1;
                        break;
                    }
                }
            }
        }
        if (!found && (size_t)i >= first_implicit_lib) {
            continue;
        }
        if (!found) {
            wasmcc_write_str(host, 1, "wasmcc: error: cannot find -l");
            wasmcc_write_str(host, 1, lname);
            wasmcc_write_str(host, 1, "\n");
            wasmcc_arena_destroy(&arena);
            return 1;
        }
    }

    /* Link and emit .wasm */
    {
        wasmcc_ir_module linked_mod;
        uint8_t *wasm_bytes = NULL;
        size_t wasm_len = 0u;
        const char *out_w = output_path != NULL ? output_path : "a.out";
        int ok;

        wasmcc_readable_name_fn readable_name = NULL;
        size_t f;

        for (f = 0u; f < frontend_count; ++f) {
            if (frontends[f] != NULL && frontends[f]->readable_name != NULL) readable_name = frontends[f]->readable_name;
        }
        /* One file is linked too: that strips dead code and data and finds unresolved names. */
        ok = wasmcc_link(
            &arena, links.items, links.count, &linked_mod, readable_name,
            host != NULL ? host->write : NULL, host != NULL ? host->user_data : NULL);
        if (stack_size != 0u) linked_mod.data_base = stack_size;
        if (ok && !wasmcc_wasm_emit(&arena, &linked_mod, &wasm_bytes, &wasm_len)) {
            wasmcc_write_str(host, 1, "wasmcc: error: there is not enough memory for the output file\n");
            ok = 0;
        }
        if (!ok) {
            wasmcc_arena_destroy(&arena);
            return 1;
        }
        if (host == NULL || host->write_file == NULL ||
            host->write_file(host->user_data, out_w, wasm_bytes, wasm_len) != 0) {
            wasmcc_write_str(host, 1, "wasmcc: error: failed to write output file\n");
            wasmcc_arena_destroy(&arena);
            return 1;
        }
    }

    wasmcc_arena_destroy(&arena);
    return 0;
}
