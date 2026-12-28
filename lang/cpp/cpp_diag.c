/* C++ error messages: reporting, template instantiation notes and spelling suggestions. */
#include "cpp_internal.h"

#include <string.h>

static void emit_inst_notes(const cx_parser *p)
{
    size_t i, shown = 0u;
    if (p->diags == NULL || p->inst_depth == 0u) return;
    for (i = p->inst_depth; i > 0u && shown < 3u; --i, ++shown) {
        const cx_inst_frame *f = &p->inst_stack[i - 1u];
        const char *msg = f->desc != NULL ? f->desc : "in template instantiation required here";
        wasmicc_diag_add(p->diags, WASMICC_DIAG_NOTE, f->span, msg, NULL);
    }
}

/* Starts parsing in a mode where errors are recorded, not reported. */
void cx_soft_enter(cx_parser *p, cx_soft_ctx *ctx, cx_soft_mode mode)
{
    ctx->mode = p->soft_mode;
    ctx->failed = p->soft_failed;
    ctx->panic = p->panic;
    ctx->pos = p->pos;
    ctx->count = p->count;
    ctx->pending_gt = p->pending_gt;
    ctx->scope = p->scope;
    ctx->full_temp_count = p->full_temp_count;
    p->soft_mode = mode;
    p->soft_failed = 0;
    p->panic = 0;
}

/* Puts the state back; returns 1 when an error was recorded. */
int cx_soft_leave(cx_parser *p, const cx_soft_ctx *ctx)
{
    int failed = p->soft_failed;
    p->soft_mode = ctx->mode;
    p->soft_failed = ctx->failed;
    p->panic = ctx->panic;
    p->pos = ctx->pos;
    p->count = ctx->count;
    p->pending_gt = ctx->pending_gt;
    p->scope = ctx->scope;
    if (failed) p->full_temp_count = ctx->full_temp_count;
    return failed;
}

void cx_error_at(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    if (p->soft_mode != CXSOFT_NONE) {
        p->soft_failed = 1;
        p->panic = 1;
        return;
    }
    if (p->panic) return;
    if (p->error_count >= 32) return;
    p->error_count++;
    p->panic = 1;
    if (p->diags != NULL) {
        wasmicc_diag_add(p->diags, WASMICC_DIAG_ERROR, sp, msg, fix);
        emit_inst_notes(p);
    }
}

void cx_error_always(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    if (p->soft_mode != CXSOFT_NONE) {
        p->soft_failed = 1;
        return;
    }
    if (p->error_count >= 32) return;
    p->error_count++;
    if (p->diags != NULL) {
        wasmicc_diag_add(p->diags, WASMICC_DIAG_ERROR, sp, msg, fix);
        emit_inst_notes(p);
    }
}

/* Reports templates that need each other without end, also while an error would only rule a template out. */
void cx_error_too_deep(cx_parser *p, wasmicc_span sp)
{
    const cx_soft_mode saved = p->soft_mode;
    p->soft_failed = 1;
    if (p->is_too_deep) return;
    p->is_too_deep = 1;
    p->soft_mode = CXSOFT_NONE;
    cx_error_always(p, sp, "template instantiation depth exceeded", NULL);
    p->soft_mode = saved;
}

static uint32_t cx_edit_dist(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    uint32_t dp[33];
    size_t i, j;
    if (la > 32u || lb > 32u) return 99u;
    for (j = 0u; j <= lb; ++j) dp[j] = (uint32_t)j;
    for (i = 1u; i <= la; ++i) {
        uint32_t prev = dp[0];
        dp[0] = (uint32_t)i;
        for (j = 1u; j <= lb; ++j) {
            uint32_t cur = dp[j];
            uint32_t cost = (a[i - 1u] == b[j - 1u]) ? 0u : 1u;
            uint32_t d1 = dp[j] + 1u;
            uint32_t d2 = dp[j - 1u] + 1u;
            uint32_t d3 = prev + cost;
            uint32_t m = d1 < d2 ? d1 : d2;
            if (d3 < m) m = d3;
            dp[j] = m;
            prev = cur;
        }
    }
    return dp[lb];
}

const char *cx_find_similar_sym(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    const char *best = NULL;
    uint32_t best_d = 3u;
    size_t nlen = strlen(name);
    if (nlen < 2u) return NULL;
    for (s = p->scope; s != NULL; s = s->parent) {
        size_t i;
        for (i = 0u; i < s->sym_count; ++i) {
            const char *cand = s->syms[i]->name;
            uint32_t d;
            if (cand == NULL || s->syms[i]->kind == WASMICC_CXSYM_TYPEDEF) continue;
            d = cx_edit_dist(name, cand);
            if (d < best_d && d <= (nlen <= 4u ? 1u : 2u)) {
                best_d = d;
                best = cand;
            }
        }
    }
    return best;
}
