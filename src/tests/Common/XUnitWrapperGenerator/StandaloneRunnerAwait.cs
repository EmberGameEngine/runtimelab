// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;

namespace XUnitWrapperGenerator;

// NAOT-LLVM: the standalone runner (one program per test, used on WebAssembly) has an asynchronous Main which awaits
// tests that return a task. Blocking on such a test needs threads, and dropping the task would lose its failures.
// The merged runners keep calling the tests synchronously.
internal static class StandaloneRunnerAwait
{
    public static bool RunnerAwaitsTasks(this AnalyzerConfigOptions options) =>
        !(options.IsMergedTestRunnerAssembly() && !options.BuildAsStandalone());

    public static bool ReturnsTask(IMethodSymbol method) =>
        method.ReturnType is INamedTypeSymbol { Name: "Task" or "ValueTask" } returnType &&
        returnType.ContainingNamespace.ToDisplayString() == "System.Threading.Tasks";
}
