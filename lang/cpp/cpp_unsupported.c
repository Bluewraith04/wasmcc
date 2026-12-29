#include "cpp_internal.h"
#include "cpp_unsupported.h"

#include <string.h>

typedef struct feature_text {
    const char *msg;
    const char *fix;
    int is_last; /* the rest of the file cannot be understood without it, so nothing more is reported */
} feature_text;

static const feature_text features[] = {
    { NULL, NULL, 0 },
    { "exceptions are not supported: wasmicc++ compiles with exceptions and RTTI disabled",
      "return a value that tells whether it worked, such as a std::optional", 0 },
    { "RTTI (dynamic_cast and typeid) is not supported: wasmicc++ compiles with exceptions and RTTI disabled",
      "call a virtual function instead", 0 },
    { "multiple inheritance is not supported", "keep one base class and make the others members", 0 },
    { "virtual inheritance is not supported", "use a member instead of a shared base class", 0 },
    { "threads are not supported", NULL, 0 },
    { "coroutines are not supported", NULL, 1 },
    { "concepts are not supported", "use 'typename' and, where needed, static_assert", 1 },
    { "modules are not supported", "use '#include'", 1 },
    { "inline assembly is not supported", NULL, 0 },
    { "complex numbers as in C are not supported", "add '#include <complex>' and write 'std::complex<double>'", 0 },
    { "the noexcept operator is not supported", NULL, 0 },
};

typedef struct feature_names {
    cx_feature feature;
    const char *names; /* with a space before and after each */
} feature_names;

/* Headers that only make sense with a feature that is missing. */
static const feature_names feature_headers[] = {
    { CXFEAT_EXCEPTIONS, " exception stdexcept " },
    { CXFEAT_RTTI, " typeinfo typeindex " },
    { CXFEAT_THREADS, " thread mutex shared_mutex condition_variable future atomic stop_token semaphore latch barrier threads.h " },
    { CXFEAT_COROUTINES, " coroutine generator " },
    { CXFEAT_CONCEPTS, " concepts " },
};

static const char later_headers[] = " ranges format compare bit numbers source_location syncstream expected print mdspan "
    "flat_map flat_set stacktrace spanstream stdfloat version ";
static const char other_headers[] = " regex filesystem locale codecvt memory_resource execution scoped_allocator strstream ";

/* Names in std that belong to a feature that is missing. */
static const feature_names feature_std_names[] = {
    { CXFEAT_EXCEPTIONS, " exception runtime_error logic_error out_of_range invalid_argument domain_error length_error "
        "range_error overflow_error underflow_error bad_exception bad_alloc bad_cast bad_function_call bad_optional_access "
        "bad_variant_access bad_any_cast bad_weak_ptr nested_exception exception_ptr current_exception rethrow_exception "
        "make_exception_ptr throw_with_nested terminate set_terminate get_terminate uncaught_exceptions system_error " },
    { CXFEAT_RTTI, " type_info type_index bad_typeid dynamic_pointer_cast " },
    { CXFEAT_THREADS, " thread this_thread jthread mutex timed_mutex recursive_mutex shared_mutex lock_guard unique_lock "
        "scoped_lock shared_lock condition_variable condition_variable_any future promise async packaged_task atomic "
        "atomic_int atomic_bool atomic_flag call_once once_flag " },
};

/* Words that are no keywords in C++17, but that nothing declares either. */
static const feature_names feature_words[] = {
    { CXFEAT_COROUTINES, " co_await co_yield co_return " },
    { CXFEAT_MODULES, " export import " },
    { CXFEAT_ASM, " __asm__ __asm " },
    { CXFEAT_COMPLEX, " _Complex " },
};

static int has_name(const char *names, const char *name)
{
    const size_t len = strlen(name);
    const char *at = names;
    if (len == 0u) return 0;
    for (; (at = strstr(at, name)) != NULL; ++at) {
        if (at[-1] == ' ' && at[len] == ' ') return 1;
    }
    return 0;
}

static cx_feature find_feature(const feature_names *list, size_t count, const char *name)
{
    size_t i;
    for (i = 0u; i < count; ++i) {
        if (has_name(list[i].names, name)) return list[i].feature;
    }
    return CXFEAT_NONE;
}

cx_feature cx_feature_of_std_name(const char *name)
{
    return find_feature(feature_std_names, sizeof(feature_std_names) / sizeof(feature_std_names[0]), name);
}

cx_feature cx_feature_of_word(const char *name)
{
    return find_feature(feature_words, sizeof(feature_words) / sizeof(feature_words[0]), name);
}

/* Reports a feature that is missing, once however often the program uses it. */
void cx_error_unsupported(cx_parser *p, cx_feature feature, wasmicc_span sp)
{
    /* the two kinds of inheritance come together */
    const unsigned bit = 1u << (feature == CXFEAT_VIRTUAL_BASES ? CXFEAT_MULTIPLE_BASES : feature);
    if (p->soft_mode == CXSOFT_NONE && !p->is_quiet) {
        if ((p->reported_features & bit) != 0u) {
            p->is_quiet = 1;
            return;
        }
        p->reported_features |= bit;
    }
    cx_error_always(p, sp, features[feature].msg, features[feature].fix);
    if (p->soft_mode == CXSOFT_NONE && features[feature].is_last) p->is_over = 1;
}

/* The message for a header that was not found. */
const char *wasmicc_cpp_missing_header(wasmicc_arena *arena, const char *name, const char **out_fix)
{
    const char *before = "included file '", *after = "' not found";
    const cx_feature feature =
        find_feature(feature_headers, sizeof(feature_headers) / sizeof(feature_headers[0]), name);
    const size_t len = strlen(name);
    size_t ignored, start;
    char *text;
    *out_fix = NULL;
    if (feature != CXFEAT_NONE) {
        *out_fix = features[feature].fix;
        return features[feature].msg;
    }
    if (has_name(later_headers, name)) {
        before = "the header '";
        after = "' belongs to a later version of C++; wasmicc++ supports C++17";
    } else if (has_name(other_headers, name)) {
        before = "the standard header '";
        after = "' is not supported";
    } else if (strcmp(name, "bits/stdc++.h") == 0) {
        *out_fix = "include the headers that you use, such as <iostream>";
    } else if (len > 2u && strcmp(name + len - 2u, ".h") == 0) {
        const char *plain = wasmicc_arena_strndup(arena, name, len - 2u);
        if (wasmicc_cpp_header_lookup(plain, &ignored) != NULL) *out_fix = "leave out '.h'";
    }
    start = strlen(before);
    text = (char *)wasmicc_arena_alloc(arena, start + len + strlen(after) + 1u);
    memcpy(text, before, start);
    memcpy(text + start, name, len);
    memcpy(text + start + len, after, strlen(after) + 1u);
    return text;
}

static int is_punct(const cx_parser *p, size_t k, wasmicc_cpp_punct_id id)
{
    return k < p->count && p->toks[k].kind == WASMICC_TOK_PUNCT && p->toks[k].subkind == id;
}

static int is_kw(const cx_parser *p, size_t k, wasmicc_cpp_kw_id id)
{
    return k < p->count && p->toks[k].kind == WASMICC_TOK_KEYWORD && p->toks[k].subkind == id;
}

/* The place of the bracket that closes the one at k. */
static size_t closing(const cx_parser *p, size_t k, wasmicc_cpp_punct_id open_p, wasmicc_cpp_punct_id close_p)
{
    int depth = 0;
    for (; k < p->count; ++k) {
        if (is_punct(p, k, open_p)) depth++;
        else if (is_punct(p, k, close_p) && --depth == 0) break;
    }
    return k;
}

/* Says whether the token at k follows the parameters of a function, and not a statement. */
static int follows_params(const cx_parser *p, size_t k)
{
    const wasmicc_tok *before;
    int depth = 0;
    if (k == 0u) return 0;
    before = &p->toks[--k];
    if (before->kind == WASMICC_TOK_IDENT) return 1; /* override, or a result type */
    if (before->kind == WASMICC_TOK_KEYWORD) return !is_kw(p, k, WASMICC_CPPKW_ELSE) && !is_kw(p, k, WASMICC_CPPKW_DO);
    if (is_punct(p, k, WASMICC_CPPPUNCT_GT) || is_punct(p, k, WASMICC_CPPPUNCT_STAR) || is_punct(p, k, WASMICC_CPPPUNCT_AMP)) return 1;
    if (!is_punct(p, k, WASMICC_CPPPUNCT_RPAREN)) return 0;
    for (; k > 0u; --k) {
        if (is_punct(p, k, WASMICC_CPPPUNCT_RPAREN)) depth++;
        else if (is_punct(p, k, WASMICC_CPPPUNCT_LPAREN) && --depth == 0) break;
    }
    if (k == 0u) return 0;
    k--;
    return !is_kw(p, k, WASMICC_CPPKW_IF) && !is_kw(p, k, WASMICC_CPPKW_WHILE) && !is_kw(p, k, WASMICC_CPPKW_FOR) &&
           !is_kw(p, k, WASMICC_CPPKW_SWITCH) && !is_kw(p, k, WASMICC_CPPKW_CONSTEXPR);
}

/* Marks the tokens from start up to end to be left out. */
static void leave_out(cx_parser *p, size_t start, size_t end)
{
    for (; start < end && start < p->count; ++start) p->toks[start].text = NULL;
}

/* Leaves out the handlers after the function body that belongs to the try at k. */
static void leave_out_handlers(cx_parser *p, size_t k)
{
    size_t end;
    for (++k; k < p->count; ++k) {
        if (is_punct(p, k, WASMICC_CPPPUNCT_LPAREN)) {
            k = closing(p, k, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
        } else if (is_punct(p, k, WASMICC_CPPPUNCT_LBRACE)) {
            const int is_body = !(p->toks[k - 1u].kind == WASMICC_TOK_IDENT || is_punct(p, k - 1u, WASMICC_CPPPUNCT_GT));
            k = closing(p, k, WASMICC_CPPPUNCT_LBRACE, WASMICC_CPPPUNCT_RBRACE);
            if (is_body) break;
        }
    }
    for (++k; is_kw(p, k, WASMICC_CPPKW_CATCH) && is_punct(p, k + 1u, WASMICC_CPPPUNCT_LPAREN); k = end) {
        end = closing(p, k + 1u, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN) + 1u;
        if (!is_punct(p, end, WASMICC_CPPPUNCT_LBRACE)) break;
        end = closing(p, end, WASMICC_CPPPUNCT_LBRACE, WASMICC_CPPPUNCT_RBRACE) + 1u;
        leave_out(p, k, end);
    }
}

/* Settles what exceptions add to the head of a function: reports "try" and "throw(int)", and reads "throw()" as "noexcept". */
void cx_settle_exception_heads(cx_parser *p)
{
    size_t i, kept = 0u;
    int is_changed = 0;
    if (p->is_unbalanced) return;
    for (i = 0u; i < p->count; ++i) {
        const int is_try = is_kw(p, i, WASMICC_CPPKW_TRY);
        if (p->toks[i].text == NULL || (!is_try && !(is_kw(p, i, WASMICC_CPPKW_THROW) && is_punct(p, i + 1u, WASMICC_CPPPUNCT_LPAREN))) ||
            !follows_params(p, i)) {
            continue;
        }
        is_changed = 1;
        if (!is_try && is_punct(p, i + 2u, WASMICC_CPPPUNCT_RPAREN)) {
            p->toks[i].subkind = WASMICC_CPPKW_NOEXCEPT;
            p->toks[i].text = "noexcept";
            p->toks[i].text_len = 8u;
            leave_out(p, i + 1u, i + 3u);
            continue;
        }
        p->is_quiet = 0;
        cx_error_unsupported(p, CXFEAT_EXCEPTIONS, p->toks[i].span);
        if (is_try) leave_out_handlers(p, i);
        leave_out(p, i, is_try ? i + 1u : closing(p, i + 1u, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN) + 1u);
    }
    if (!is_changed) return;
    for (i = 0u; i < p->count; ++i) {
        if (p->toks[i].text != NULL || p->toks[i].kind == WASMICC_TOK_EOF) p->toks[kept++] = p->toks[i];
    }
    p->count = kept;
    p->total = kept;
}
