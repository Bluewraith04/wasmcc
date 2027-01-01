#ifndef _WASMCC_MATH_H
#define _WASMCC_MATH_H

#ifdef __cplusplus
extern "C" {
#endif

typedef float float_t;
typedef double double_t;

#define HUGE_VAL  (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define HUGE_VALL (__builtin_huge_val())
#define INFINITY  (__builtin_inff())
#define NAN       (__builtin_nanf(""))

#define FP_NAN       0
#define FP_INFINITE  1
#define FP_ZERO      2
#define FP_SUBNORMAL 3
#define FP_NORMAL    4

#define FP_ILOGB0   (-2147483647 - 1)
#define FP_ILOGBNAN (-2147483647 - 1)

#define MATH_ERRNO       1
#define MATH_ERREXCEPT   2
#define math_errhandling 2

#define M_E        2.71828182845904523536
#define M_LOG2E    1.44269504088896340736
#define M_LOG10E   0.43429448190325182765
#define M_LN2      0.69314718055994530942
#define M_LN10     2.30258509299404568402
#define M_PI       3.14159265358979323846
#define M_PI_2     1.57079632679489661923
#define M_PI_4     0.78539816339744830962
#define M_1_PI     0.31830988618379067154
#define M_2_PI     0.63661977236758134308
#define M_2_SQRTPI 1.12837916709551257390
#define M_SQRT2    1.41421356237309504880
#define M_SQRT1_2  0.70710678118654752440

int __wasmcc_isnan(double x);
int __wasmcc_isinf(double x);
int __wasmcc_isfinite(double x);
int __wasmcc_signbit(double x);
int __wasmcc_fpclassify(double x);
int __wasmcc_fpclassifyf(float x);

#define isnan(x)       __wasmcc_isnan((double)(x))
#define isinf(x)       __wasmcc_isinf((double)(x))
#define isfinite(x)    __wasmcc_isfinite((double)(x))
#define signbit(x)     __wasmcc_signbit((double)(x))
#define fpclassify(x) \
    (sizeof(x) == sizeof(float) ? __wasmcc_fpclassifyf((float)(x)) : __wasmcc_fpclassify((double)(x)))
#define isnormal(x)    (fpclassify(x) == FP_NORMAL)

#define isunordered(x, y)    (isnan(x) || isnan(y))
#define isgreater(x, y)      (!isunordered(x, y) && (x) > (y))
#define isgreaterequal(x, y) (!isunordered(x, y) && (x) >= (y))
#define isless(x, y)         (!isunordered(x, y) && (x) < (y))
#define islessequal(x, y)    (!isunordered(x, y) && (x) <= (y))
#define islessgreater(x, y)  (!isunordered(x, y) && ((x) < (y) || (x) > (y)))

#define __WASMCC_MATH3(name) \
    double name(double x); float name##f(float x); long double name##l(long double x);
#define __WASMCC_MATH3_2(name) \
    double name(double x, double y); float name##f(float x, float y); \
    long double name##l(long double x, long double y);

__WASMCC_MATH3(fabs)
__WASMCC_MATH3(floor)
__WASMCC_MATH3(ceil)
__WASMCC_MATH3(trunc)
__WASMCC_MATH3(round)
__WASMCC_MATH3(rint)
__WASMCC_MATH3(nearbyint)
__WASMCC_MATH3(sqrt)
__WASMCC_MATH3(cbrt)
__WASMCC_MATH3(sin)
__WASMCC_MATH3(cos)
__WASMCC_MATH3(tan)
__WASMCC_MATH3(asin)
__WASMCC_MATH3(acos)
__WASMCC_MATH3(atan)
__WASMCC_MATH3(sinh)
__WASMCC_MATH3(cosh)
__WASMCC_MATH3(tanh)
__WASMCC_MATH3(asinh)
__WASMCC_MATH3(acosh)
__WASMCC_MATH3(atanh)
__WASMCC_MATH3(exp)
__WASMCC_MATH3(exp2)
__WASMCC_MATH3(expm1)
__WASMCC_MATH3(log)
__WASMCC_MATH3(log2)
__WASMCC_MATH3(log10)
__WASMCC_MATH3(log1p)
__WASMCC_MATH3(logb)
__WASMCC_MATH3(erf)
__WASMCC_MATH3(erfc)
__WASMCC_MATH3(tgamma)
__WASMCC_MATH3(lgamma)

__WASMCC_MATH3_2(fmod)
__WASMCC_MATH3_2(remainder)
__WASMCC_MATH3_2(copysign)
__WASMCC_MATH3_2(fmin)
__WASMCC_MATH3_2(fmax)
__WASMCC_MATH3_2(fdim)
__WASMCC_MATH3_2(hypot)
__WASMCC_MATH3_2(atan2)
__WASMCC_MATH3_2(pow)
__WASMCC_MATH3_2(nextafter)

double fma(double x, double y, double z);
float fmaf(float x, float y, float z);
long double fmal(long double x, long double y, long double z);

double ldexp(double x, int exp);
float ldexpf(float x, int exp);
long double ldexpl(long double x, int exp);
double scalbn(double x, int n);
float scalbnf(float x, int n);
long double scalbnl(long double x, int n);
double scalbln(double x, long n);
float scalblnf(float x, long n);
long double scalblnl(long double x, long n);
double frexp(double x, int *exp);
float frexpf(float x, int *exp);
long double frexpl(long double x, int *exp);
double modf(double x, double *iptr);
float modff(float x, float *iptr);
long double modfl(long double x, long double *iptr);
double remquo(double x, double y, int *quo);
float remquof(float x, float y, int *quo);
long double remquol(long double x, long double y, int *quo);
int ilogb(double x);
int ilogbf(float x);
int ilogbl(long double x);
long lround(double x);
long lroundf(float x);
long lroundl(long double x);
long long llround(double x);
long long llroundf(float x);
long long llroundl(long double x);
long lrint(double x);
long lrintf(float x);
long lrintl(long double x);
long long llrint(double x);
long long llrintf(float x);
long long llrintl(long double x);
double nan(const char *tag);
float nanf(const char *tag);
long double nanl(const char *tag);
double nexttoward(double x, long double y);
float nexttowardf(float x, long double y);
long double nexttowardl(long double x, long double y);

#undef __WASMCC_MATH3
#undef __WASMCC_MATH3_2


#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
#include <cmath>
#endif
#endif /* _WASMCC_MATH_H */
