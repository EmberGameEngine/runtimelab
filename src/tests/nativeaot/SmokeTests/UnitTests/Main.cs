// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System;
using System.Runtime.CompilerServices;

bool success = true;

// NAOT-LLVM: BasicThreading runs without threads too, it only starts them where Thread.Start works.
success &= RunTest(BasicThreading.Run);
success &= RunTest(Delegates.Run);
success &= RunTest(Generics.Run);
success &= RunTest(Interfaces.Run);
// TODO-LLVM: skipped on WebAssembly without threads; run it once threads are supported. See issue #426.
#if !CODEGEN_WASM || WASM_THREADS
success &= RunTest(Threading.Run);
#endif
success &= RunTest(Devirtualization.Run);
success &= RunTest(StackTraces.Run);
success &= RunTest(Ordering.Run);
success &= RunTest(MiscTests.Run);
// NAOT-LLVM: Exercise lowering of scalar intrinsics and memory accesses in the native smoke suite.
success &= RunTest(LlvmCodegenTests.Run);

// TODO-LLVM: exits with 0 instead of the upstream 100 because WASI hosts only report success or failure; remove once the launcher maps the exit code (wasi:cli exit-with-code). See issue #40.
return success ? 0 : 1;

static bool RunTest(Func<int> t, [CallerArgumentExpression(nameof(t))] string name = null)
{
    Console.WriteLine($"===== Running test {name} =====");
    bool success = true;
    try
    {
        success = t() == 100;
    }
    catch (Exception ex)
    {
        Console.WriteLine(ex.ToString());
        success = false;
    }
    Console.WriteLine($"===== Test {name} {(success ? "succeeded" : "failed")} =====");
    return success;
}
