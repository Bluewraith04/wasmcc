/* Turns linked names back into what the program says, such as "Shape::area() const". */
#include "cpp_mangle.h"

#include <string.h>

/* A type as text: a declared name would stand between left and right. */
typedef struct type_text {
    const char *left;
    const char *right;
    int needs_parens; /* a function or an array: a pointer to it is written in parentheses */
} type_text;

typedef struct name_reader {
    wasmicc_arena *arena;
    const char *s;
    type_text *seen; /* what S_, S0_ and so on refer to */
    size_t seen_count;
    size_t seen_cap;
    unsigned depth;
    int has_failed;
} name_reader;

#define MAX_TEXT 4096u
#define MAX_DEPTH 200u

static type_text read_type(name_reader *r);

static const char *join(name_reader *r, const char *a, const char *b, const char *c)
{
    const size_t an = strlen(a), bn = strlen(b), cn = strlen(c);
    char *out;
    if (an + bn + cn > MAX_TEXT) {
        r->has_failed = 1;
        return "";
    }
    out = (char *)wasmicc_arena_alloc(r->arena, an + bn + cn + 1u);
    memcpy(out, a, an);
    memcpy(out + an, b, bn);
    memcpy(out + an + bn, c, cn + 1u);
    return out;
}

static const char *whole(name_reader *r, type_text t) { return join(r, t.left, t.right, ""); }

static type_text plain(const char *text)
{
    type_text t;
    t.left = text;
    t.right = "";
    t.needs_parens = 0;
    return t;
}

static int fail(name_reader *r)
{
    r->has_failed = 1;
    return 0;
}

static void remember(name_reader *r, type_text t)
{
    if (r->seen_count == r->seen_cap) {
        const size_t cap = r->seen_cap * 2u + 16u;
        type_text *grown = (type_text *)wasmicc_arena_alloc(r->arena, cap * sizeof(*grown));
        if (r->seen_count > 0u) memcpy(grown, r->seen, r->seen_count * sizeof(*grown));
        r->seen = grown;
        r->seen_cap = cap;
    }
    r->seen[r->seen_count++] = t;
}

static int is_digit(char c) { return c >= '0' && c <= '9'; }

/* Reads "3foo"; NULL when the text ends too early. */
static const char *read_source_name(name_reader *r)
{
    size_t n = 0u, k;
    const char *start;
    while (is_digit(*r->s) && n < MAX_TEXT) n = n * 10u + (size_t)(*r->s++ - '0');
    start = r->s;
    if (n == 0u || memchr(start, '\0', n) != NULL) {
        fail(r);
        return "";
    }
    r->s += n;
    if (n == 11u && strncmp(start, "_GLOBAL__N_1", n) == 0) return "(anonymous namespace)";
    for (k = 1u; k + 1u < n; ++k) if (start[k] == '.' && is_digit(start[k + 1u])) n = k; /* the function around a local class */
    return n > 9u && strncmp(start, "__lambda_", 9u) == 0 ? "lambda" : wasmicc_arena_strndup(r->arena, start, n);
}

/* Reads S_, S0_ or a name in std that has a short form. */
static type_text read_reference(name_reader *r)
{
    static const struct { char code; const char *text; } known[] = {
        { 'a', "std::allocator" }, { 'b', "std::basic_string" }, { 's', "std::string" },
        { 'i', "std::istream" }, { 'o', "std::ostream" }, { 'd', "std::iostream" }
    };
    size_t i, n = 0u;
    r->s++;
    for (i = 0u; i < sizeof(known) / sizeof(known[0]); ++i) {
        if (*r->s != known[i].code) continue;
        r->s++;
        return plain(known[i].text);
    }
    if (*r->s != '_') {
        while ((is_digit(*r->s) || (*r->s >= 'A' && *r->s <= 'Z')) && n < MAX_TEXT) {
            n = n * 36u + (size_t)(is_digit(*r->s) ? *r->s - '0' : *r->s - 'A' + 10);
            r->s++;
        }
        n++;
    }
    if (*r->s != '_' || n >= r->seen_count) {
        fail(r);
        return plain("");
    }
    r->s++;
    return r->seen[n];
}

/* The class's own name at the end of text, without its scope and arguments: what its constructor is called. */
static const char *own_name(name_reader *r, const char *text)
{
    size_t end = strlen(text), at;
    int depth = 0;
    for (at = end; at > 0u; --at) {
        const char c = text[at - 1u];
        if (c == '>') depth++;
        else if (c == '<' && --depth == 0) end = at - 1u;
        else if (c == ':' && depth == 0) break;
    }
    return end > at ? wasmicc_arena_strndup(r->arena, text + at, end - at) : text;
}

/* Reads one name without its scope; home is the text of the scope. */
static const char *read_part(name_reader *r, const char *home)
{
    const char *op;
    if (is_digit(*r->s)) return read_source_name(r);
    if (r->s[0] == '\0' || r->s[1] == '\0') {
        fail(r);
        return "";
    }
    if ((r->s[0] == 'C' || r->s[0] == 'D') && is_digit(r->s[1])) {
        const int is_dtor = r->s[0] == 'D';
        r->s += 2;
        return is_dtor ? join(r, "~", own_name(r, home), "") : own_name(r, home);
    }
    if (r->s[0] == 'c' && r->s[1] == 'v') {
        r->s += 2;
        return join(r, "operator ", whole(r, read_type(r)), "");
    }
    if (r->s[0] == 'l' && r->s[1] == 'i') {
        r->s += 2;
        return join(r, "operator\"\"", read_source_name(r), "");
    }
    op = wasmicc_cx_op_of_code(r->s);
    if (op == NULL) {
        fail(r);
        return "";
    }
    r->s += 2;
    return join(r, "operator", op, "");
}

/* Says whether arg is what the library fills in when a program leaves out that argument. */
static int is_usual_arg(const char *arg, const char *first)
{
    static const char *const names[] = { "allocator", "char_traits", "less", "equal_to", "hash", "default_delete" };
    size_t i;
    if (strncmp(arg, "std::", 5u) != 0 || strstr(arg, first) == NULL) return 0;
    for (i = 0u; i < sizeof(names) / sizeof(names[0]); ++i) {
        const size_t n = strlen(names[i]);
        if (strncmp(arg + 5, names[i], n) == 0 && arg[5u + n] == '<') return 1;
    }
    return 0;
}

static const char *read_literal(name_reader *r)
{
    const char kind = r->s[1], *digits, *value;
    type_text type;
    int is_neg;
    r->s++;
    type = read_type(r);
    is_neg = *r->s == 'n';
    if (is_neg) r->s++;
    for (digits = r->s; is_digit(*r->s);) r->s++;
    if (r->s == digits || *r->s != 'E') {
        fail(r);
        return "";
    }
    value = join(r, is_neg ? "-" : "", wasmicc_arena_strndup(r->arena, digits, (size_t)(r->s - digits)), "");
    r->s++;
    if (kind == 'b') return value[0] == '0' ? "false" : "true";
    if (kind == 'c' && !is_neg && r->s - digits <= 4) {
        int code = 0;
        for (; is_digit(*digits); ++digits) code = code * 10 + (*digits - '0');
        if (code >= 32 && code < 127) {
            char text[4] = { '\'', '?', '\'', '\0' };
            text[1] = (char)code;
            return join(r, text, "", "");
        }
    }
    return kind == 'N' || kind == 'S' || is_digit(kind) ? join(r, join(r, "(", whole(r, type), ")"), value, "") : value;
}

/* Reads arguments up to their E and adds them to list; usual counts the last ones that may be left out. */
static const char *read_args(name_reader *r, const char *list, const char **first, const char **short_list)
{
    r->s++;
    if (++r->depth > MAX_DEPTH) fail(r);
    while (*r->s != 'E' && !r->has_failed) {
        const char *one;
        if (*r->s == 'J') {
            list = read_args(r, list, first, short_list);
            *short_list = list;
            continue;
        }
        one = *r->s == 'L' ? read_literal(r) : whole(r, read_type(r));
        list = join(r, list, list[0] != '\0' ? ", " : "", one);
        if (*first == NULL) *first = one;
        else if (is_usual_arg(one, *first)) continue;
        *short_list = list;
    }
    if (!r->has_failed) r->s++;
    r->depth--;
    return list;
}

/* Reads "I...E" after name; a class of the library is shown without its usual last arguments. */
static const char *read_template_args(name_reader *r, const char *name, int is_type, int is_nested)
{
    const char *first = NULL, *short_list = "", *list = read_args(r, "", &first, &short_list);
    const int keeps_all = strcmp(name, "std::tuple") == 0 || strcmp(name, "std::pair") == 0 || strcmp(name, "std::variant") == 0;
    if ((is_type || (is_nested && *r->s != 'E')) && !keeps_all && strncmp(name, "std::", 5u) == 0) list = short_list;
    return join(r, join(r, name, "<", list), ">", "");
}

/* Reads a name with its scope. For a function, has_result says whether its result type follows. */
static const char *read_name(name_reader *r, int is_type, const char **quals, int *has_result)
{
    const int is_nested = *r->s == 'N';
    const char *text = "";
    int has_part = 0, is_special = 0;
    *has_result = 0;
    if (is_nested) {
        const char *q = "";
        for (r->s++; *r->s == 'K' || *r->s == 'R' || *r->s == 'O'; r->s++) q = join(r, q, *r->s == 'K' ? " const" : *r->s == 'R' ? " &" : " &&", "");
        if (quals != NULL) *quals = q;
    }
    if (r->s[0] == 'S' && r->s[1] == 't') {
        text = "std";
        r->s += 2;
    } else if (r->s[0] == 'S') {
        text = whole(r, read_reference(r));
        has_part = 1;
    }
    while (!r->has_failed) {
        int is_last;
        if (*r->s == 'I' && has_part) {
            text = read_template_args(r, text, is_type, is_nested);
            is_last = is_nested ? *r->s == 'E' : 1;
            *has_result = !is_special;
        } else if (is_nested && *r->s == 'E') {
            r->s++;
            break;
        } else if (!is_nested && has_part) {
            break;
        } else {
            is_special = (*r->s == 'C' || *r->s == 'D') && is_digit(r->s[1]);
            text = join(r, text, text[0] != '\0' ? "::" : "", read_part(r, text));
            has_part = 1;
            *has_result = 0;
            is_last = is_nested ? *r->s == 'E' : *r->s != 'I';
        }
        if (is_type || !is_last) remember(r, plain(text));
    }
    return text;
}

static type_text add_mark(name_reader *r, type_text t, const char *mark)
{
    const size_t n = strlen(t.left);
    const char last = n > 0u ? t.left[n - 1u] : ' ';
    if (t.needs_parens) {
        t.left = join(r, t.left, " (", mark);
        t.right = join(r, ")", t.right, "");
        t.needs_parens = 0;
    } else {
        t.left = join(r, t.left, last == '*' || last == '&' || last == '(' ? "" : " ", mark);
    }
    return t;
}

/* Reads the types up to the end of a list as "(int, double)". */
static const char *read_params(name_reader *r)
{
    const char *list = "(";
    size_t n = 0u;
    if (*r->s == 'v') {
        r->s++;
        return "()";
    }
    while (*r->s != '\0' && *r->s != 'E' && *r->s != '_' && !r->has_failed) list = join(r, list, n++ > 0u ? ", " : "", whole(r, read_type(r)));
    return join(r, list, ")", "");
}

static const char *builtin_type(char c)
{
    static const struct { char code; const char *text; } known[] = {
        { 'v', "void" }, { 'b', "bool" }, { 'c', "char" }, { 'a', "signed char" }, { 'h', "unsigned char" },
        { 'w', "wchar_t" }, { 's', "short" }, { 't', "unsigned short" }, { 'i', "int" }, { 'j', "unsigned int" },
        { 'l', "long" }, { 'm', "unsigned long" }, { 'x', "long long" }, { 'y', "unsigned long long" },
        { 'f', "float" }, { 'd', "double" }, { 'e', "long double" }, { 'z', "..." }
    };
    size_t i;
    for (i = 0u; i < sizeof(known) / sizeof(known[0]); ++i) if (known[i].code == c) return known[i].text;
    return NULL;
}

static type_text read_type_inside(name_reader *r)
{
    const char c = *r->s, *text;
    type_text t = plain("");
    int unused;
    if (c == 'S' && r->s[1] != 't') {
        t = read_reference(r);
        if (*r->s != 'I') return t;
        t = plain(read_template_args(r, t.left, 1, 0));
        remember(r, t);
        return t;
    }
    if (c == 'N' || c == 'S' || is_digit(c)) return plain(read_name(r, 1, NULL, &unused));
    if (c == 'D') {
        text = r->s[1] == 's' ? "char16_t" : r->s[1] == 'i' ? "char32_t" : r->s[1] == 'n' ? "std::nullptr_t" : NULL;
        if (text == NULL) fail(r);
        else r->s += 2;
        return plain(text != NULL ? text : "");
    }
    text = builtin_type(c);
    if (text != NULL) {
        r->s++;
        return plain(text);
    }
    if (c == '\0') {
        fail(r);
        return t;
    }
    r->s++;
    switch (c) {
    case 'P': t = add_mark(r, read_type(r), "*"); break;
    case 'R': t = add_mark(r, read_type(r), "&"); break;
    case 'O': t = add_mark(r, read_type(r), "&&"); break;
    case 'V':
    case 'K': {
        const char *cv = c == 'V' ? "volatile" : "const";
        size_t n;
        if (c == 'V' && *r->s == 'K') {
            r->s++;
            cv = "const volatile";
        }
        if (*r->s == 'F') { /* a const member function, inside the type of a pointer to it */
            r->s++;
            t.left = whole(r, read_type(r));
            t.right = join(r, read_params(r), " ", cv);
            t.needs_parens = 1;
            if (*r->s == 'E') r->s++;
            else fail(r);
            break;
        }
        t = read_type(r);
        n = strlen(t.left);
        if (n > 0u && t.left[n - 1u] == '*') t.left = join(r, t.left, cv, "");
        else t.left = join(r, cv, " ", t.left);
        break;
    }
    case 'F':
        t.left = whole(r, read_type(r));
        t.right = read_params(r);
        t.needs_parens = 1;
        if (*r->s == 'E') r->s++;
        else fail(r);
        break;
    case 'A': {
        const char *digits = r->s, *len;
        while (is_digit(*r->s)) r->s++;
        len = r->s > digits ? wasmicc_arena_strndup(r->arena, digits, (size_t)(r->s - digits)) : "";
        if (*r->s == '_') r->s++;
        else fail(r);
        t = read_type(r);
        t.right = join(r, join(r, "[", len, "]"), t.right, "");
        t.needs_parens = 1;
        break;
    }
    case 'M':
        text = whole(r, read_type(r));
        t = add_mark(r, read_type(r), join(r, text, "::*", ""));
        break;
    default:
        fail(r);
        return t;
    }
    remember(r, t);
    return t;
}

static type_text read_type(name_reader *r)
{
    type_text t = plain("");
    if (r->has_failed || ++r->depth > MAX_DEPTH) {
        fail(r);
        return t;
    }
    t = read_type_inside(r);
    r->depth--;
    return t;
}

const char *wasmicc_cx_demangle(wasmicc_arena *arena, const char *name)
{
    name_reader r;
    const char *text, *quals = "";
    int has_result = 0;
    if (name != NULL && strncmp(name, "__wasmicc_lstat_", 16u) == 0) { /* a static local variable: number and name */
        for (text = name + 16; is_digit(*text); ++text) {}
        return text[0] == '_' && text[1] != '\0' ? text + 1 : name;
    }
    if (name == NULL || strncmp(name, "_Z", 2u) != 0) return name;
    memset(&r, 0, sizeof(r));
    r.arena = arena;
    r.s = name + 2;
    text = read_name(&r, 0, &quals, &has_result);
    if (*r.s != '\0' && !r.has_failed) {
        const char *params;
        if (has_result) (void)read_type(&r); /* messages do not show it */
        params = read_params(&r);
        text = join(&r, text, params, quals);
    }
    /* the name of an inherited constructor is followed by that of the base's constructor */
    return r.has_failed || (*r.s != '\0' && strncmp(r.s, "__Z", 3u) != 0) ? name : text;
}
