#define _CRT_SECURE_NO_WARNINGS
#include "c_ast.h"
#include "c_build.h"
#include "c_lower.h"
#include "c_lex_tables.h"
#include "c_parser.h"
#include "c_type.h"
#include "pp/pp.h"
#include "source/arena.h"
#include "source/diag.h"
#include "source/source.h"
#include "wasm_emit/wasm_emit.h"
#include "wasm_link/wasm_link.h"
#include "wasm_link/wasm_obj.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define TEST_ASSERT(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            g_failures++; \
        } \
    } while (0)

static void test_wasm32_abi_layout(void)
{
    wasmcc_arena arena;
    wasmcc_c_type *st;
    wasmcc_c_field fields[3];
    wasmcc_c_type *un;
    wasmcc_c_field ufields[2];

    wasmcc_arena_init(&arena, 0u);

    /* struct { char a; int b; char c; } -> size 12, align 4, offsets 0, 4, 8 */
    st = wasmcc_c_type_struct(&arena, "S");
    memset(fields, 0, sizeof(fields));
    fields[0].name = "a"; fields[0].type = wasmcc_c_type_prim(WASMCC_CTYPE_CHAR);
    fields[1].name = "b"; fields[1].type = wasmcc_c_type_prim(WASMCC_CTYPE_INT);
    fields[2].name = "c"; fields[2].type = wasmcc_c_type_prim(WASMCC_CTYPE_CHAR);
    wasmcc_c_type_layout_struct(st, fields, 3u);

    TEST_ASSERT(st->size == 12u);
    TEST_ASSERT(st->align == 4u);
    TEST_ASSERT(fields[0].offset == 0u);
    TEST_ASSERT(fields[1].offset == 4u);
    TEST_ASSERT(fields[2].offset == 8u);

    /* union { char a; long long b; } -> size 8, align 8 */
    un = wasmcc_c_type_union(&arena, "U");
    memset(ufields, 0, sizeof(ufields));
    ufields[0].name = "a"; ufields[0].type = wasmcc_c_type_prim(WASMCC_CTYPE_CHAR);
    ufields[1].name = "b"; ufields[1].type = wasmcc_c_type_prim(WASMCC_CTYPE_LLONG);
    wasmcc_c_type_layout_union(un, ufields, 2u);

    TEST_ASSERT(un->size == 8u);
    TEST_ASSERT(un->align == 8u);
    TEST_ASSERT(ufields[0].offset == 0u);
    TEST_ASSERT(ufields[1].offset == 0u);

    wasmcc_arena_destroy(&arena);
}

static void test_parse_c_subset_and_escape(void)
{
    wasmcc_arena arena;
    wasmcc_source_mgr src;
    wasmcc_diag_list diags;
    wasmcc_pp pp;
    wasmcc_pp_opts opts;
    wasmcc_file_id fid;
    wasmcc_tok *toks = NULL;
    size_t count = 0u;
    wasmcc_c_tu tu;
    const char code[] =
        "#include <stdint.h>\n"
        "#include <wasmcc.h>\n"
        "struct Point { int32_t x; int32_t y; };\n"
        "WASMCC_IMPORT(\"env\", \"log_i32\")\n"
        "void log_i32(int32_t v);\n"
        "WASMCC_EXPORT(\"sum_pts\")\n"
        "int32_t sum_pts(int32_t n) {\n"
        "    struct Point p;\n"
        "    struct Point *pp_ptr = &p;\n"
        "    int32_t scalar = 0;\n"
        "    int32_t arr[4];\n"
        "    p.x = 3;\n"
        "    pp_ptr->y = 4;\n"
        "    arr[0] = pp_ptr->x + pp_ptr->y;\n"
        "    for (int32_t i = 0; i < n; i = i + 1) {\n"
        "        scalar += arr[0];\n"
        "    }\n"
        "    if (sizeof(struct Point) == 8) {\n"
        "        log_i32(scalar);\n"
        "    }\n"
        "    return scalar;\n"
        "}\n";

    wasmcc_arena_init(&arena, 0u);
    wasmcc_source_init(&src, &arena, NULL);
    wasmcc_diag_init(&diags, &arena, 0u);
    memset(&opts, 0, sizeof(opts));
    opts.tables = wasmcc_c_lex_tables();
    wasmcc_pp_init(&pp, &arena, &src, &diags, &opts);

    fid = wasmcc_source_add_buffer(&src, "prog.c", code, sizeof(code) - 1u);
    TEST_ASSERT(wasmcc_pp_process_file(&pp, fid, &toks, &count) == 1);
    TEST_ASSERT(wasmcc_c_parse(&arena, &diags, toks, count, NULL, &tu) == 1);
    TEST_ASSERT(wasmcc_diag_error_count(&diags) == 0u);

    /* Expect 2 decls: imported log_i32 and exported sum_pts */
    TEST_ASSERT(tu.decl_count == 2u);
    TEST_ASSERT(strcmp(tu.decls[0]->import_module, "env") == 0);
    TEST_ASSERT(strcmp(tu.decls[0]->import_name, "log_i32") == 0);
    TEST_ASSERT(strcmp(tu.decls[1]->export_name, "sum_pts") == 0);

    /* Escape analysis: 'p' (&p) and 'arr' (decayed) must have addr_taken == 1; 'scalar' == 0 */
    {
        wasmcc_c_stmt *body = tu.decls[1]->body;
        wasmcc_c_stmt *s_p = body->as.block.stmts[0];
        wasmcc_c_stmt *s_scalar = body->as.block.stmts[2];
        wasmcc_c_stmt *s_arr = body->as.block.stmts[3];
        TEST_ASSERT(s_p->as.var_decl.sym->addr_taken == 1);
        TEST_ASSERT(s_scalar->as.var_decl.sym->addr_taken == 0);
        TEST_ASSERT(s_arr->as.var_decl.sym->addr_taken == 1);
    }

    wasmcc_arena_destroy(&arena);
}

static void test_semantic_errors(void)
{
    wasmcc_arena arena;
    wasmcc_source_mgr src;
    wasmcc_diag_list diags;
    wasmcc_pp pp;
    wasmcc_pp_opts opts;
    wasmcc_file_id fid;
    wasmcc_tok *toks = NULL;
    size_t count = 0u;
    wasmcc_c_tu tu;
    const char bad_code[] =
        "struct A { int x; };\n"
        "int f(void) {\n"
        "    struct A a;\n"
        "    return a.missing + unknown_var;\n"
        "}\n";

    wasmcc_arena_init(&arena, 0u);
    wasmcc_source_init(&src, &arena, NULL);
    wasmcc_diag_init(&diags, &arena, 0u);
    memset(&opts, 0, sizeof(opts));
    opts.tables = wasmcc_c_lex_tables();
    wasmcc_pp_init(&pp, &arena, &src, &diags, &opts);

    fid = wasmcc_source_add_buffer(&src, "bad.c", bad_code, sizeof(bad_code) - 1u);
    TEST_ASSERT(wasmcc_pp_process_file(&pp, fid, &toks, &count) == 1);
    TEST_ASSERT(wasmcc_c_parse(&arena, &diags, toks, count, NULL, &tu) == 0);
    TEST_ASSERT(wasmcc_diag_error_count(&diags) == 2u);

    wasmcc_arena_destroy(&arena);
}

/* Adds an exported function to tu: ret name(params) { body }. */
static void add_func(wasmcc_arena *arena, wasmcc_c_tu *tu, const char *name, const wasmcc_c_type *ret,
                     wasmcc_c_sym **params, size_t param_count, wasmcc_c_stmt *body)
{
    const wasmcc_c_type **ptypes = (const wasmcc_c_type **)wasmcc_arena_alloc(arena, param_count * sizeof(*ptypes));
    wasmcc_c_decl *d = (wasmcc_c_decl *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_c_decl));
    wasmcc_span span;
    size_t i;
    memset(&span, 0, sizeof(span));
    for (i = 0u; i < param_count; ++i) ptypes[i] = params[i]->type;
    d->kind = WASMCC_CDECL_FUNC;
    d->sym = wasmcc_c_new_sym(arena, name, wasmcc_c_type_func(arena, ret, ptypes, param_count, 0), WASMCC_CSYM_FUNC, span);
    d->export_name = name;
    d->params = params;
    d->param_count = param_count;
    d->body = body;
    tu->decls[tu->decl_count++] = d;
}

/* A return statement inside a block: { return e; } */
static wasmcc_c_stmt *block_return(wasmcc_arena *arena, wasmcc_c_expr *e)
{
    wasmcc_span span;
    wasmcc_c_stmt *ret, *blk;
    memset(&span, 0, sizeof(span));
    ret = wasmcc_c_new_stmt(arena, WASMCC_CSTMT_RETURN, span);
    ret->as.ret_stmt.expr = e;
    blk = wasmcc_c_new_stmt(arena, WASMCC_CSTMT_BLOCK, span);
    blk->as.block.stmts = (wasmcc_c_stmt **)wasmcc_arena_alloc(arena, sizeof(wasmcc_c_stmt *));
    blk->as.block.stmts[0] = ret;
    blk->as.block.count = 1u;
    return blk;
}

/*
 * A tree built with the builders, not the parser, lowers and emits: other frontends rely on this.
 *   long long mul64(long long a, long long b) { return a * b + 1; }
 *   double avg(double x, int n) { return x / n; }          (int converted to double)
 *   int narrow(int v) { return (unsigned char)v + (v > 0 ? 1 : 2); }
 * With an output path, the module is written there so a test script can run it.
 */
static void test_builders_lower(const char *out_path)
{
    wasmcc_arena arena;
    wasmcc_diag_list diags;
    wasmcc_c_tu tu;
    wasmcc_ir_module mod;
    wasmcc_span span;
    wasmcc_c_sym *p64[2], *pavg[2], *pn[1], *px;
    const wasmcc_c_type *ll = wasmcc_c_type_prim(WASMCC_CTYPE_LLONG);
    const wasmcc_c_type *dbl = wasmcc_c_type_prim(WASMCC_CTYPE_DOUBLE);
    const wasmcc_c_type *i32 = wasmcc_c_type_prim(WASMCC_CTYPE_INT);
    wasmcc_c_expr *e;
    uint8_t *bytes = NULL;
    size_t len = 0u;

    wasmcc_arena_init(&arena, 0u);
    wasmcc_diag_init(&diags, &arena, 0u);
    memset(&span, 0, sizeof(span));
    memset(&tu, 0, sizeof(tu));
    tu.arena = &arena;
    tu.decls = (wasmcc_c_decl **)wasmcc_arena_alloc(&arena, 8u * sizeof(wasmcc_c_decl *));

    p64[0] = wasmcc_c_new_sym(&arena, "a", ll, WASMCC_CSYM_PARAM, span);
    p64[1] = wasmcc_c_new_sym(&arena, "b", ll, WASMCC_CSYM_PARAM, span);
    e = wasmcc_c_build_binary(&arena, WASMCC_CBIN_MUL,
        wasmcc_c_build_ident(&arena, p64[0], span), wasmcc_c_build_ident(&arena, p64[1], span), span);
    e = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD, e, wasmcc_c_build_int(&arena, 1, i32, span), span);
    TEST_ASSERT(e->type == ll);
    add_func(&arena, &tu, "mul64", ll, p64, 2u, block_return(&arena, e));

    pavg[0] = wasmcc_c_new_sym(&arena, "x", dbl, WASMCC_CSYM_PARAM, span);
    pavg[1] = wasmcc_c_new_sym(&arena, "n", i32, WASMCC_CSYM_PARAM, span);
    e = wasmcc_c_build_binary(&arena, WASMCC_CBIN_DIV,
        wasmcc_c_build_ident(&arena, pavg[0], span), wasmcc_c_build_ident(&arena, pavg[1], span), span);
    TEST_ASSERT(e->type == dbl);
    add_func(&arena, &tu, "avg", dbl, pavg, 2u, block_return(&arena, e));

    pn[0] = wasmcc_c_new_sym(&arena, "v", i32, WASMCC_CSYM_PARAM, span);
    e = wasmcc_c_build_ternary(&arena,
        wasmcc_c_build_binary(&arena, WASMCC_CBIN_GT, wasmcc_c_build_ident(&arena, pn[0], span), wasmcc_c_build_int(&arena, 0, i32, span), span),
        wasmcc_c_build_int(&arena, 1, i32, span), wasmcc_c_build_int(&arena, 2, i32, span), span);
    e = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD,
        wasmcc_c_build_cast(&arena, wasmcc_c_type_prim(WASMCC_CTYPE_UCHAR), wasmcc_c_build_ident(&arena, pn[0], span), span), e, span);
    TEST_ASSERT(e->type == i32);
    add_func(&arena, &tu, "narrow", i32, pn, 1u, block_return(&arena, e));

    /* Statement expression: ({ int t = x * 2; t += 1; t + 3; }) */
    {
        wasmcc_c_sym *lt = wasmcc_c_new_sym(&arena, "t", i32, WASMCC_CSYM_LOCAL, span);
        wasmcc_c_stmt **stmts = (wasmcc_c_stmt **)wasmcc_arena_alloc(&arena, 2u * sizeof(wasmcc_c_stmt *));
        wasmcc_c_expr *res_expr;
        px = wasmcc_c_new_sym(&arena, "x", i32, WASMCC_CSYM_PARAM, span);
        stmts[0] = wasmcc_c_new_stmt(&arena, WASMCC_CSTMT_VAR_DECL, span);
        stmts[0]->as.var_decl.sym = lt;
        stmts[0]->as.var_decl.init = wasmcc_c_build_binary(&arena, WASMCC_CBIN_MUL,
            wasmcc_c_build_ident(&arena, px, span), wasmcc_c_build_int(&arena, 2, i32, span), span);
        stmts[1] = wasmcc_c_new_stmt(&arena, WASMCC_CSTMT_EXPR, span);
        stmts[1]->as.expr_stmt.expr = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD_ASSIGN,
            wasmcc_c_build_ident(&arena, lt, span), wasmcc_c_build_int(&arena, 1, i32, span), span);
        res_expr = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD,
            wasmcc_c_build_ident(&arena, lt, span), wasmcc_c_build_int(&arena, 3, i32, span), span);
        e = wasmcc_c_build_stmt_expr(&arena, stmts, 2u, res_expr, span);
        TEST_ASSERT(e->type == i32);
        add_func(&arena, &tu, "stmt_expr_sum", i32, &px, 1u, block_return(&arena, e));
    }

    TEST_ASSERT(wasmcc_c_lower(&arena, &diags, &tu, 0, 0, &mod) == 1);
    TEST_ASSERT(wasmcc_diag_error_count(&diags) == 0u);
    TEST_ASSERT(wasmcc_wasm_emit(&arena, &mod, &bytes, &len) == 1);
    TEST_ASSERT(len > 8u && bytes != NULL && memcmp(bytes, "\0asm", 4u) == 0);
    if (out_path != NULL && bytes != NULL) {
        FILE *f = fopen(out_path, "wb");
        TEST_ASSERT(f != NULL);
        if (f != NULL) {
            TEST_ASSERT(fwrite(bytes, 1u, len, f) == len);
            fclose(f);
        }
    }
    wasmcc_arena_destroy(&arena);
}

static void test_weak_and_init_linking(const char *out_path)
{
    wasmcc_arena arena;
    wasmcc_diag_list diags;
    wasmcc_span span;
    const wasmcc_c_type *i32 = wasmcc_c_type_prim(WASMCC_CTYPE_INT);
    const wasmcc_c_type *vty = wasmcc_c_type_prim(WASMCC_CTYPE_VOID);
    wasmcc_c_tu tu_a, tu_b;
    wasmcc_ir_module mod_a, mod_b, obj_a, obj_b, linked;
    uint8_t *bytes_a = NULL, *bytes_b = NULL, *wasm_bytes = NULL;
    size_t len_a = 0u, len_b = 0u, wasm_len = 0u;
    const char *err = NULL;
    wasmcc_link_input inputs[2];

    wasmcc_arena_init(&arena, 0u);
    wasmcc_diag_init(&diags, &arena, 0u);
    memset(&span, 0, sizeof(span));

    /* Module A: weak w_dedup()=10, weak w_over()=20, weak g_w=5, init_a() adds 100 to g_acc, main calls all + emits. */
    memset(&tu_a, 0, sizeof(tu_a));
    tu_a.arena = &arena;
    tu_a.decls = (wasmcc_c_decl **)wasmcc_arena_alloc(&arena, 8u * sizeof(wasmcc_c_decl *));
    {
        wasmcc_c_sym *g_acc = wasmcc_c_new_sym(&arena, "g_acc", i32, WASMCC_CSYM_GLOBAL, span);
        wasmcc_c_sym *g_w = wasmcc_c_new_sym(&arena, "g_w", i32, WASMCC_CSYM_GLOBAL, span);
        wasmcc_c_sym *emit_sym = wasmcc_c_new_sym(&arena, "emit",
            wasmcc_c_type_func(&arena, vty, &i32, 1u, 0), WASMCC_CSYM_FUNC, span);
        wasmcc_c_decl *d_acc, *d_w, *d_emit, *d_init;
        wasmcc_c_stmt *s_inc, *s_blk;
        wasmcc_c_expr *call_dedup, *call_over, *sum;

        g_w->is_weak = 1;
        d_acc = (wasmcc_c_decl *)wasmcc_arena_calloc(&arena, 1u, sizeof(wasmcc_c_decl));
        d_acc->kind = WASMCC_CDECL_GLOBAL_VAR; d_acc->sym = g_acc;
        d_acc->init = wasmcc_c_build_int(&arena, 0, i32, span);
        tu_a.decls[tu_a.decl_count++] = d_acc;

        d_w = (wasmcc_c_decl *)wasmcc_arena_calloc(&arena, 1u, sizeof(wasmcc_c_decl));
        d_w->kind = WASMCC_CDECL_GLOBAL_VAR; d_w->sym = g_w;
        d_w->init = wasmcc_c_build_int(&arena, 5, i32, span);
        tu_a.decls[tu_a.decl_count++] = d_w;

        emit_sym->is_extern = 1;
        d_emit = (wasmcc_c_decl *)wasmcc_arena_calloc(&arena, 1u, sizeof(wasmcc_c_decl));
        d_emit->kind = WASMCC_CDECL_FUNC; d_emit->sym = emit_sym;
        d_emit->import_module = "env"; d_emit->import_name = "emit";
        tu_a.decls[tu_a.decl_count++] = d_emit;

        add_func(&arena, &tu_a, "w_dedup", i32, NULL, 0u,
            block_return(&arena, wasmcc_c_build_int(&arena, 10, i32, span)));
        tu_a.decls[tu_a.decl_count - 1u]->sym->is_weak = 1;
        tu_a.decls[tu_a.decl_count - 1u]->export_name = NULL;

        add_func(&arena, &tu_a, "w_over", i32, NULL, 0u,
            block_return(&arena, wasmcc_c_build_int(&arena, 20, i32, span)));
        tu_a.decls[tu_a.decl_count - 1u]->sym->is_weak = 1;
        tu_a.decls[tu_a.decl_count - 1u]->export_name = NULL;

        /* init_a: g_acc = g_acc + 100; emit(1); */
        s_blk = wasmcc_c_new_stmt(&arena, WASMCC_CSTMT_BLOCK, span);
        s_blk->as.block.stmts = (wasmcc_c_stmt **)wasmcc_arena_alloc(&arena, 2u * sizeof(wasmcc_c_stmt *));
        s_blk->as.block.count = 2u;
        s_inc = wasmcc_c_new_stmt(&arena, WASMCC_CSTMT_EXPR, span);
        s_inc->as.expr_stmt.expr = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD_ASSIGN,
            wasmcc_c_build_ident(&arena, g_acc, span), wasmcc_c_build_int(&arena, 100, i32, span), span);
        s_blk->as.block.stmts[0] = s_inc;
        s_blk->as.block.stmts[1] = wasmcc_c_new_stmt(&arena, WASMCC_CSTMT_EXPR, span);
        {
            wasmcc_c_expr **args1 = (wasmcc_c_expr **)wasmcc_arena_alloc(&arena, sizeof(wasmcc_c_expr *));
            args1[0] = wasmcc_c_build_int(&arena, 1, i32, span);
            s_blk->as.block.stmts[1]->as.expr_stmt.expr = wasmcc_c_build_call(
                &arena, wasmcc_c_build_ident(&arena, emit_sym, span), args1, 1u, span);
        }
        add_func(&arena, &tu_a, "init_a", vty, NULL, 0u, s_blk);
        d_init = tu_a.decls[tu_a.decl_count - 1u];
        d_init->sym->is_static = 1;
        d_init->export_name = NULL;
        d_init->is_init = 1;

        /* main: return g_acc + w_dedup() + w_over() + g_w; */
        call_dedup = wasmcc_c_build_call(&arena,
            wasmcc_c_build_ident(&arena, tu_a.decls[3]->sym, span), NULL, 0u, span);
        call_over = wasmcc_c_build_call(&arena,
            wasmcc_c_build_ident(&arena, tu_a.decls[4]->sym, span), NULL, 0u, span);
        sum = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD,
            wasmcc_c_build_ident(&arena, g_acc, span), call_dedup, span);
        sum = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD, sum, call_over, span);
        sum = wasmcc_c_build_binary(&arena, WASMCC_CBIN_ADD, sum,
            wasmcc_c_build_ident(&arena, g_w, span), span);
        add_func(&arena, &tu_a, "main", i32, NULL, 0u, block_return(&arena, sum));
    }

    /* Module B: weak w_dedup()=999 (loses), strong w_over()=30 (wins), strong g_w=7 (wins), init_b() emits 2. */
    memset(&tu_b, 0, sizeof(tu_b));
    tu_b.arena = &arena;
    tu_b.decls = (wasmcc_c_decl **)wasmcc_arena_alloc(&arena, 8u * sizeof(wasmcc_c_decl *));
    {
        wasmcc_c_sym *g_w = wasmcc_c_new_sym(&arena, "g_w", i32, WASMCC_CSYM_GLOBAL, span);
        wasmcc_c_sym *emit_sym = wasmcc_c_new_sym(&arena, "emit",
            wasmcc_c_type_func(&arena, vty, &i32, 1u, 0), WASMCC_CSYM_FUNC, span);
        wasmcc_c_decl *d_w, *d_emit, *d_init;
        wasmcc_c_stmt *s_blk;
        wasmcc_c_expr **args2;

        d_w = (wasmcc_c_decl *)wasmcc_arena_calloc(&arena, 1u, sizeof(wasmcc_c_decl));
        d_w->kind = WASMCC_CDECL_GLOBAL_VAR; d_w->sym = g_w;
        d_w->init = wasmcc_c_build_int(&arena, 7, i32, span);
        tu_b.decls[tu_b.decl_count++] = d_w;

        emit_sym->is_extern = 1;
        d_emit = (wasmcc_c_decl *)wasmcc_arena_calloc(&arena, 1u, sizeof(wasmcc_c_decl));
        d_emit->kind = WASMCC_CDECL_FUNC; d_emit->sym = emit_sym;
        d_emit->import_module = "env"; d_emit->import_name = "emit";
        tu_b.decls[tu_b.decl_count++] = d_emit;

        add_func(&arena, &tu_b, "w_dedup", i32, NULL, 0u,
            block_return(&arena, wasmcc_c_build_int(&arena, 999, i32, span)));
        tu_b.decls[tu_b.decl_count - 1u]->sym->is_weak = 1;
        tu_b.decls[tu_b.decl_count - 1u]->export_name = NULL;

        add_func(&arena, &tu_b, "w_over", i32, NULL, 0u,
            block_return(&arena, wasmcc_c_build_int(&arena, 30, i32, span)));
        tu_b.decls[tu_b.decl_count - 1u]->export_name = NULL;

        s_blk = wasmcc_c_new_stmt(&arena, WASMCC_CSTMT_BLOCK, span);
        s_blk->as.block.stmts = (wasmcc_c_stmt **)wasmcc_arena_alloc(&arena, sizeof(wasmcc_c_stmt *));
        s_blk->as.block.count = 1u;
        s_blk->as.block.stmts[0] = wasmcc_c_new_stmt(&arena, WASMCC_CSTMT_EXPR, span);
        args2 = (wasmcc_c_expr **)wasmcc_arena_alloc(&arena, sizeof(wasmcc_c_expr *));
        args2[0] = wasmcc_c_build_int(&arena, 2, i32, span);
        s_blk->as.block.stmts[0]->as.expr_stmt.expr = wasmcc_c_build_call(
            &arena, wasmcc_c_build_ident(&arena, emit_sym, span), args2, 1u, span);
        add_func(&arena, &tu_b, "init_b", vty, NULL, 0u, s_blk);
        d_init = tu_b.decls[tu_b.decl_count - 1u];
        d_init->sym->is_static = 1;
        d_init->export_name = NULL;
        d_init->is_init = 1;
    }

    TEST_ASSERT(wasmcc_c_lower(&arena, &diags, &tu_a, 0, 0, &mod_a) == 1);
    TEST_ASSERT(wasmcc_c_lower(&arena, &diags, &tu_b, 0, 0, &mod_b) == 1);
    TEST_ASSERT(wasmcc_obj_write(&arena, &mod_a, &bytes_a, &len_a) == 1);
    TEST_ASSERT(wasmcc_obj_write(&arena, &mod_b, &bytes_b, &len_b) == 1);
    TEST_ASSERT(wasmcc_obj_read(&arena, bytes_a, len_a, &obj_a, &err) == 1);
    TEST_ASSERT(wasmcc_obj_read(&arena, bytes_b, len_b, &obj_b, &err) == 1);
    TEST_ASSERT(obj_a.init_func_count == 1u && obj_b.init_func_count == 1u);

    inputs[0].mod = &obj_a; inputs[0].filename = "a.o"; inputs[0].is_library = 0;
    inputs[1].mod = &obj_b; inputs[1].filename = "b.o"; inputs[1].is_library = 0;
    TEST_ASSERT(wasmcc_link(&arena, inputs, 2u, &linked, NULL, NULL, NULL) == 1);
    TEST_ASSERT(wasmcc_wasm_emit(&arena, &linked, &wasm_bytes, &wasm_len) == 1);
    if (out_path != NULL && wasm_bytes != NULL) {
        FILE *f = fopen(out_path, "wb");
        TEST_ASSERT(f != NULL);
        if (f != NULL) {
            TEST_ASSERT(fwrite(wasm_bytes, 1u, wasm_len, f) == wasm_len);
            fclose(f);
        }
    }
    wasmcc_arena_destroy(&arena);
}

int main(int argc, char **argv)
{
    test_wasm32_abi_layout();
    test_parse_c_subset_and_escape();
    test_semantic_errors();
    test_builders_lower(argc > 1 ? argv[1] : NULL);
    test_weak_and_init_linking(argc > 2 ? argv[2] : NULL);

    if (g_failures != 0) {
        fprintf(stderr, "wasmcc_c_tests: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("wasmcc_c_tests: all checks passed\n");
    return 0;
}
