/** C programs with one mistake at "@", and the exact message for it. Those with "warning" still compile. */
const inMain = (body, message, more = {}) => ({ code: `int main(void) {\n${body}\nreturn 0;\n}\n`, message, ...more });
const CAST = "write a cast if this is meant";
const CONST_FIX = "make the new pointer point to const";
const OPERATOR = "this operator does not work on values of these types";

export const C_MISTAKES = [
    // Changing something const
    inMain("const int a = 1; a @= 2;", "'a' is const, so it cannot be changed"),
    inMain("int const a = 1; a @+= 2;", "'a' is const, so it cannot be changed"),
    inMain("const int a = 1; a@++;", "'a' is const, so it cannot be changed"),
    inMain("const int a = 1; @--a;", "'a' is const, so it cannot be changed"),
    inMain("int v = 1; const int *p = &v; *p @= 2;", "this is const, so it cannot be changed"),
    inMain("int v = 1; const int *p = &v; p[0] @= 2;", "this is const, so it cannot be changed"),
    inMain("int v = 1; int *const p = &v; p @= 0;", "'p' is const, so it cannot be changed"),
    inMain("const int a[3] = {1}; a[1] @= 2;", "this is const, so it cannot be changed"),
    inMain("const int a[2][2] = {{1}}; a[1][0] @= 2;", "this is const, so it cannot be changed"),
    inMain("typedef const int C; C a = 1; a @= 2;", "'a' is const, so it cannot be changed"),
    inMain("struct S { int x; }; const struct S s = {1}; s.x @= 2;", "'x' is const, so it cannot be changed"),
    inMain("struct S { const int x; int y; } s = {1, 2}; s.y = 3; s.x @= 2;", "'x' is const, so it cannot be changed"),
    inMain("struct S { const int x; } s = {1}, t = {2}; s @= t;", "'s' has a const member, so it cannot be changed as a whole"),
    inMain("struct S { int x; } v = {1}; const struct S *p = &v; p->x @= 2;", "'x' is const, so it cannot be changed"),
    inMain("const char (*p)[3] = 0; (*p)[1] @= 'a';", "this is const, so it cannot be changed"),
    { code: "int f(const int n) { n @= 1; return n; }\nint main(void) { return f(1); }\n", message: "'n' is const, so it cannot be changed" },
    { code: "int f(const char s[]) { s[0] @= 1; return 0; }\nint main(void) { return f(\"a\"); }\n", message: "this is const, so it cannot be changed" },
    { code: "const int limit = 5;\nint main(void) { limit @= 1; return 0; }\n", message: "'limit' is const, so it cannot be changed" },
    inMain("const int a = 1; int *p = @&a; *p = 2;", "this pointer is to something const, but the new one may change it", { fix: CONST_FIX, warning: 1 }),
    inMain("const char *s = \"a\"; char *t = @s; (void)t;", "this pointer is to something const, but the new one may change it", { fix: CONST_FIX, warning: 1 }),

    // Assigning to a value
    inMain("int a = 1; a + 1 @= 2;", "only a variable or another object in memory can be changed, not a value"),
    inMain("5 @= 2;", "only a variable or another object in memory can be changed, not a value"),
    inMain("int a[2], b[2]; b[0] = 1; a @= b;", "an array cannot be assigned to as a whole", { fix: "copy it with memcpy or strcpy" }),

    // Pointers and numbers
    inMain("int x; x = @\"abc\";", "a pointer does not convert to a number", { fix: "write '*' in front to use the value it points to" }),
    inMain("int v = 1; int *p = &v; int x = @p;", "a pointer does not convert to a number", { fix: "write '*' in front to use the value it points to" }),
    inMain("int v = 1; int *p = @v;", "a number does not convert to a pointer", { fix: CAST }),
    inMain("int *p = @5;", "a number does not convert to a pointer", { fix: CAST }),
    inMain("struct S { int *p; } s = {@7};", "a number does not convert to a pointer", { fix: CAST }),
    inMain("double d = 1; int *p = @&d;", "these pointers point to different types", { fix: CAST, warning: 1 }),
    inMain("int v = 1; int *p = &v; if (p @== 5) return 1;", "this compares a pointer with a number", { fix: CAST, warning: 1 }),
    { code: "int *f(int n) { return @n; }\nint main(void) { return f(0) != 0; }\n", message: "a number does not convert to a pointer", fix: CAST },

    // Structs
    inMain("struct A { int x; } a = {1}; int b = @a;", "a struct or union does not convert to a number or a pointer"),
    inMain("struct A { int x; } a; a = @1;", "a number or a pointer does not convert to a struct or union"),
    inMain("struct A { int x; } a = {1}; struct B { int x; } b; b = @a;", "these are two different struct or union types"),
    inMain("struct A { int x; } a = {1}; if (@a) return 1;", "a condition must be a number or a pointer"),
    inMain("struct A { int x; } a = {1}; return a @+ 1;", OPERATOR),

    // Operators
    inMain("int v = 1; int *p = &v; p @* 2;", OPERATOR),
    inMain("double d = 1; int x = d @% 2;", OPERATOR),
    inMain("double d = 1; int x = @~d;", "this operator does not work on a value of this type"),
    inMain("int v = 1; int *p = &v; p @+= p;", OPERATOR),
    inMain("double d = 1; switch (@d) { default: break; }", "a switch needs an integer"),

    // Calls
    inMain("int a = 1; a@();", "'a' is not a function, so it cannot be called"),
    inMain("5@();", "this is not a function, so it cannot be called"),
    { code: "int f(int a) { return a; }\nint main(void) { return f@(0, 1); }\n", message: "'f' needs 1 argument, not 2" },
    { code: "int f(int a, int b) { return a + b; }\nint main(void) { return f@(0); }\n", message: "'f' needs 2 arguments, not 1" },
    { code: "int f(void) { return 0; }\nint main(void) { return f@(1); }\n", message: "'f' takes no arguments" },
    { code: "int f(int a, ...) { return a; }\nint main(void) { return f@(); }\n", message: "'f' needs at least 1 argument, not 0" },
    { code: "int f(int a) { return a; }\nint main(void) { int (*p)(int) = f; return (*p)@(); }\n", message: "this function needs 1 argument, not 0" },
    { code: "int f(int *a) { return *a; }\nint main(void) { return f(@1.5); }\n", message: "a number does not convert to a pointer", fix: CAST },
    { code: "int f(a) int a; { return a; }\nint main(void) { return f@(0, 1); }\n", message: "'f' needs 1 argument, not 2", warning: 1 },
    { code: "void f(void) {}\nint main(void) { int x = f@(); return x; }\n", message: "this gives no value, because its type is void" },

    // Return
    { code: "void f(void) { @return 1; }\nint main(void) { f(); return 0; }\n", message: "this function returns nothing, because its type is void", fix: "remove the value after 'return'" },
    { code: "int f(int a) { if (a) @return; return 1; }\nint main(void) { return f(0); }\n", message: "this function must return a value", fix: "write the value after 'return'" },

    // Labels
    inMain("goto @end;", "this function has no label 'end'"),
    inMain("a: ; { @a: ; }", "this function already has a label 'a'"),
    inMain("int n = 3; goto @in; { int a[n]; in: a[0] = 1; }", "the goto to 'in' enters the scope of an array of variable length"),
    inMain("int n = 3; switch (n) { int a[n]; @case 3: a[0] = 1; }", "this label is in the scope of an array of variable length"),
    inMain("@case 1: ;", "a case or default label must be inside a switch"),
];

/** Correct C that the checks behind C_MISTAKES must accept without a message. */
export const C_CORRECT = `#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
typedef const int CI;
typedef struct Node { const char *name; struct Node *next; int (*call)(int); } Node;
struct Outer { const int fixed; struct { int inner; } part; const struct { int k; } locked; int after; };
static int twice(int n) { return n * 2; }
static int first(const char *s, int n) { n++; s++; return *s + n; }
static int before = (const int)3, following;
static struct WithConst { const int c; int m; } shared;
static int by_value(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static int total(int n, ...) { va_list ap; int s = 0; va_start(ap, n); while (n--) s += va_arg(ap, int); va_end(ap); return s; }
static void nothing(void) { return; }
static void passes(void) { nothing(); }
typedef int (*Fn)(int);
static const Fn table[2] = { twice, &twice };
static void *any(void *p) { return p; }
static int row(const int (*m)[2]) { return m[1][0]; }
int main(void) {
    int a = (const int)3, b, m[3] = {3, 1, 2};
    const int *p = &a; const int *const *pp = &p; const char *s = "ab"; char text[] = "cd", *t = text;
    CI grid[2][2] = {{1, 2}, {3, 4}};
    struct Outer o = {1, {2}, {3}, 4};
    Node n = {"n", 0, twice}, *np = &n;
    int *none = 0, *more = NULL, *cast = (int *)16, *block = malloc(sizeof *block);
    void *raw = m; int *back = raw; unsigned *u = (unsigned *)m; unsigned char *bytes = (unsigned char *)text;
    int (*f)(int) = &twice, (*const g)(int) = twice;
    _Bool set = p; long addr = (long)p; FILE *out = stdout; double d = 'a'; int from_double = 1.5;
    b = 4; before = 5; following = 6; shared.m = 7; p = m; s++; *t = 'x'; t[1] = 'y';
    o.after++; o.part.inner = 9; np->next = np; np->name = "z"; np->call = f; none = a ? more : 0; more = a ? 0 : m;
    *block = 1; a += 2.5; p += 1; p--; d = p - m; if (!none && set && out) nothing();
    if (p == m || p > m || none == 0 || 0 != none || s) passes();
    qsort(m, 3, sizeof m[0], by_value); any(np); any(f ? m : 0); memcpy(m, &a, 0);
    printf("%d %d %d %d %d\\n", first(s, 1), total(2, 1, 2), table[1](4), (*f)(2) + g(1), row(grid) + **pp + grid[1][1]);
    free(block); (void)cast; (void)addr; (void)back; (void)u; (void)bytes; (void)d; (void)from_double; (void)b;
    { const int i = 1; int k = i; k++; (void)k; } for (const char *q = text; *q; q++) { (void)q; }
    return 0;
}
`;
