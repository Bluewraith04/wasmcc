// X series: negative tests for non-goals (exceptions, RTTI, multiple/virtual inheritance).
// Each must be rejected with one clear diagnostic naming the unsupported feature.
const c = String.raw;
const AREA = "C++ negative (X series)";
const neg = (o) => ({ lang: "cpp", area: AREA, status: "reject", ...o });

export const CPP_NEGATIVE = [
    neg({
        id: "x_throw_expr", stage: 14, expectError: "exception",
        title: "Reject standalone throw expression",
        code: c`int main() { throw 42; }
`,
    }),
    neg({
        id: "x_try_catch", stage: 14, expectError: "exception",
        title: "Reject try/catch block",
        code: c`int main() { try { return 0; } catch (...) { return 1; } }
`,
    }),
    neg({
        id: "x_typeid_expr", stage: 14, expectError: "rtti",
        title: "Reject typeid expression",
        code: c`int main() { int x = 0; (void)typeid(x); return 0; }
`,
    }),
    neg({
        id: "x_dynamic_cast_ref", stage: 14, expectError: "rtti",
        title: "Reject dynamic_cast on references",
        code: c`struct B { virtual ~B() {} };
struct D : B {};
int main() { B b; D &d = dynamic_cast<D &>(b); (void)d; return 0; }
`,
    }),
    neg({
        id: "x_virtual_inheritance", stage: 6, expectError: "inheritance",
        title: "Reject virtual base class inheritance",
        code: c`struct B { int x; };
struct D : virtual B {};
int main() { D d; d.x = 1; return d.x; }
`,
    }),
    neg({
        id: "x_multiple_inheritance_3", stage: 6, expectError: "multiple inheritance",
        title: "Reject multiple inheritance with three bases",
        code: c`struct A { int a; };
struct B { int b; };
struct C { int c; };
struct D : A, B, C {};
int main() { D d; d.a = 1; return d.a; }
`,
    }),
];
