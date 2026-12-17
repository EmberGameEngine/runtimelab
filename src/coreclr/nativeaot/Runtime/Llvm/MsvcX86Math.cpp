// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// The 32-bit x86 Microsoft C runtime defines the C89 float math functions only inline in <math.h>, as calls to
// the double functions. LLVM code (e. g. "frem float" or MathF) calls them as library functions, so define them
// here the same way. Do not include <math.h>: its inline definitions would conflict with these.
// The runtime defaults to __stdcall (/Gz), but the C library uses the C convention.

#ifndef _M_IX86
#error This file is only for the 32-bit x86 Microsoft C runtime.
#endif

#define DECLARE_DOUBLE1(name) extern "C" double __cdecl name(double x);
#define DECLARE_DOUBLE2(name) extern "C" double __cdecl name(double x, double y);
#define DEFINE_FLOAT1(name) extern "C" float __cdecl name##f(float x) { return (float)name(x); }
#define DEFINE_FLOAT2(name) extern "C" float __cdecl name##f(float x, float y) { return (float)name(x, y); }

#define MATH_FUNCTIONS1(X) X(acos) X(asin) X(atan) X(ceil) X(cos) X(cosh) X(exp) X(floor) X(log) X(log10) X(sin) X(sinh) X(sqrt) X(tan) X(tanh)
#define MATH_FUNCTIONS2(X) X(atan2) X(fmod)

MATH_FUNCTIONS1(DECLARE_DOUBLE1)
MATH_FUNCTIONS2(DECLARE_DOUBLE2)
MATH_FUNCTIONS1(DEFINE_FLOAT1)
MATH_FUNCTIONS2(DEFINE_FLOAT2)

extern "C" double __cdecl modf(double x, double* integral);

extern "C" float __cdecl modff(float x, float* integral)
{
    double integralValue;
    float fraction = (float)modf(x, &integralValue);
    *integral = (float)integralValue;
    return fraction;
}
