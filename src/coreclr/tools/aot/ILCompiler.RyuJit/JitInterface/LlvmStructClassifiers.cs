// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using ILCompiler.DependencyAnalysis.Llvm;
using ILCompiler.DependencyAnalysis.Wasm;
using Internal.TypeSystem;

namespace Internal.JitInterface
{
    // NAOT-LLVM: the struct classifiers of the LLVM targets (see "ILlvmStructClassifier").
    public static class LlvmStructClassifiers
    {
        public static ILlvmStructClassifier Create(TargetDetails target) =>
            target.IsWasm ? new WasmStructClassifier(WasmLowering.LowerToAbiType) : new NativeStructClassifier();

        // The managed ABI keeps the scalar wrapper rule, the native one follows the platform's C ABI.
        private sealed class NativeStructClassifier : ILlvmStructClassifier
        {
            public TypeDesc GetScalarType(TypeDesc type) => LlvmMethodAbi.GetPrimitiveTypeForTrivialStruct(type);

            public LlvmValueType ClassifyNativeStruct(TypeDesc type, bool isReturn, bool vectorCall) =>
                LlvmNativeAbi.ClassifyStruct(type, isReturn, vectorCall);
        }
    }
}
