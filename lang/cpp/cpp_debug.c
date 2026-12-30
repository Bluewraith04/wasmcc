/* Debug records of C++ programs: the types of the user's variables and the layout of every class they reach. */
#include "cpp_internal.h"

#include <string.h>

typedef struct record_maker {
    cx_parser *p;
    wasmicc_cx_tu *tu;
    size_t cap;
    const wasmicc_cx_type **types; /* classes and enums; those before done have their record */
    size_t count, done, type_cap;
} record_maker;

/* Remembers a local variable of the user for its debug record. */
void cx_note_debug_var(cx_parser *p, wasmicc_cx_sym *sym)
{
    if (!p->debug_info || sym->name == NULL || sym->name[0] == '_' || cx_in_library(p, sym->span)) return;
    if (p->debug_var_count == p->debug_var_cap) {
        const size_t nc = p->debug_var_cap * 2u + 32u;
        wasmicc_cx_sym **ns = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, nc * sizeof(*ns));
        if (p->debug_var_count > 0u) memcpy(ns, p->debug_vars, p->debug_var_count * sizeof(*ns));
        p->debug_vars = ns;
        p->debug_var_cap = nc;
    }
    p->debug_vars[p->debug_var_count++] = sym;
}

static const char *number(const cx_parser *p, int64_t v)
{
    const uint64_t u = v < 0 ? (uint64_t)(-(v + 1)) + 1u : (uint64_t)v;
    uint64_t rest = u;
    char digits[22];
    size_t at = sizeof(digits) - 1u;
    digits[at] = '\0';
    do digits[--at] = (char)('0' + rest % 10u); while ((rest /= 10u) != 0u);
    if (v < 0) digits[--at] = '-';
    return cx_join(p, digits + at, "", "");
}

/* Adds the classes and enums that ty is built from to the list. */
static void reach(record_maker *m, const wasmicc_cx_type *ty)
{
    size_t i;
    while (ty != NULL && (ty->kind == WASMICC_CX_PTR || wasmicc_cx_type_is_ref(ty) || ty->kind == WASMICC_CX_ARRAY)) {
        ty = ty->kind == WASMICC_CX_ARRAY ? ty->elem : ty->pointee;
    }
    if (ty == NULL) return;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind != WASMICC_CX_ENUM && (!cx_type_is_record(ty) || ty->cls == NULL || !ty->is_complete)) return;
    for (i = 0u; i < m->count; ++i) if (wasmicc_cx_type_equal_unqual(m->types[i], ty)) return;
    if (m->count == m->type_cap) {
        const size_t nc = m->type_cap * 2u + 32u;
        const wasmicc_cx_type **nt = (const wasmicc_cx_type **)wasmicc_arena_alloc(m->p->arena, nc * sizeof(*nt));
        if (m->count > 0u) memcpy(nt, m->types, m->count * sizeof(*nt));
        m->types = nt;
        m->type_cap = nc;
    }
    m->types[m->count++] = ty;
    if (ty->tag == NULL) ((wasmicc_cx_type *)ty)->tag = cx_join(m->p, "__unnamed_", number(m->p, (int64_t)m->count), "");
}

static void add_record(record_maker *m, wasmicc_cx_debug_kind kind, const char *name, const char *detail)
{
    if (m->tu->record_count == m->cap) {
        const size_t nc = m->cap * 2u + 32u;
        wasmicc_cx_debug_record *nr = (wasmicc_cx_debug_record *)wasmicc_arena_alloc(m->p->arena, nc * sizeof(*nr));
        if (m->tu->record_count > 0u) memcpy(nr, m->tu->records, m->tu->record_count * sizeof(*nr));
        m->tu->records = nr;
        m->cap = nc;
    }
    m->tu->records[m->tu->record_count].kind = kind;
    m->tu->records[m->tu->record_count].name = name;
    m->tu->records[m->tu->record_count++].detail = detail;
}

/* Gives sym the text of its type for the debug data, once that type is known. */
static void describe(record_maker *m, wasmicc_cx_sym *sym)
{
    static const char local_static[] = "__wasmicc_lstat_";
    if (sym == NULL || sym->type == NULL || sym->debug_type != NULL || cx_type_is_dependent(sym->type)) return;
    reach(m, sym->type); /* first, as it numbers unnamed classes */
    sym->debug_type = cx_type_text(m->p, sym->type);
    if (strncmp(sym->mangled_name, local_static, sizeof(local_static) - 1u) == 0) {
        sym->mangled_name = cx_join(m->p, sym->mangled_name, "_", sym->name); /* wasmicc_cx_demangle shows only the end */
    }
}

static const wasmicc_cx_type *own_field_type(const wasmicc_cx_type *rec, const char *name)
{
    size_t i;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &rec->cls->members[i];
        if (cx_is_own_field(rec, m) && m->name != NULL && strcmp(m->name, name) == 0) return m->type;
    }
    return NULL;
}

/* The size, then a line for each part: offset, name, type and, for a bit-field, its first bit and width. */
static const char *class_detail(record_maker *m, const wasmicc_cx_type *rec)
{
    const cx_parser *p = m->p;
    const char *text = number(p, (int64_t)rec->c_type->size);
    size_t i;
    for (i = 0u; i < rec->c_type->field_count; ++i) {
        const wasmicc_c_field *f = &rec->c_type->fields[i];
        const wasmicc_cx_type *ty = NULL;
        const char *name = f->name, *type;
        if (name == NULL || f->is_anon) continue; /* its members follow under their own names */
        if (strcmp(name, "__vptr") == 0) {
            name = ":virtual";
            type = "";
        } else {
            if (strcmp(name, "__base") == 0) {
                name = ":base";
                ty = rec->cls->base_class;
            } else {
                ty = own_field_type(rec, name);
            }
            if (ty == NULL) continue;
            reach(m, ty);
            type = cx_type_text(p, ty);
        }
        text = cx_join(p, text, "\n", number(p, (int64_t)f->offset));
        text = cx_join(p, text, "\t", name);
        text = cx_join(p, text, "\t", type);
        if (f->is_bitfield) {
            text = cx_join(p, text, "\t", number(p, (int64_t)f->bit_offset));
            text = cx_join(p, text, "\t", number(p, (int64_t)f->bit_width));
        }
    }
    return text;
}

/* The underlying type, then a line for each name with its value. */
static const char *enum_detail(const cx_parser *p, const wasmicc_cx_type *ty)
{
    const char *text = ty->enum_underlying != NULL ? cx_type_text(p, ty->enum_underlying) : "int";
    size_t i;
    for (i = 0u; i < ty->enum_count; ++i) {
        text = cx_join(p, text, "\n", ty->enum_names[i]);
        text = cx_join(p, text, "\t", number(p, ty->enum_vals[i]));
    }
    return text;
}

/* Fills in the type texts and layout records when the whole file has been read. */
void cx_finish_debug(cx_parser *p, wasmicc_cx_tu *tu)
{
    record_maker m;
    size_t i, k;
    const cx_namespace *helpers = cx_find_child_ns(p->global_ns, "__wasmicc", 1, 0);
    if (!p->debug_info) return;
    if (helpers != NULL) tu->call_place = cx_lookup_sym_in(helpers->scope, "call_place");
    if (tu->call_place != NULL && !tu->call_place->is_used) tu->call_place = NULL;
    memset(&m, 0, sizeof(m));
    m.p = p;
    m.tu = tu;
    p->names_scopes = 1;
    add_record(&m, WASMICC_CXDEBUG_LANGUAGE, "c++", "");
    for (i = 0u; i < p->debug_var_count; ++i) describe(&m, p->debug_vars[i]);
    for (i = 0u; i < tu->decl_count; ++i) {
        const wasmicc_cx_decl *d = tu->decls[i];
        if (d->sym == NULL || cx_in_library(p, d->span)) continue;
        if (d->kind == WASMICC_CXDECL_GLOBAL_VAR && d->sym->name != NULL && d->sym->name[0] != '_') describe(&m, d->sym);
        for (k = 0u; d->body != NULL && k < d->param_count; ++k) {
            if (d->params[k]->name != NULL && d->params[k]->name[0] != '_') describe(&m, d->params[k]);
        }
    }
    while (m.done < m.count) {
        const wasmicc_cx_type *ty = m.types[m.done++];
        const char *name = cx_type_text(p, ty);
        if (ty->kind == WASMICC_CX_ENUM) {
            add_record(&m, WASMICC_CXDEBUG_ENUM, name, enum_detail(p, ty));
            continue;
        }
        add_record(&m, WASMICC_CXDEBUG_CLASS, name, class_detail(&m, ty));
        if (ty->cls->vtable_sym != NULL) ty->cls->vtable_sym->debug_type = cx_join(p, "virtual table of ", name, "");
    }
    p->names_scopes = 0;
}
