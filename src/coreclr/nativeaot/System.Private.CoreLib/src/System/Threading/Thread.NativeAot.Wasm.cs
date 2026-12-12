// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

namespace System.Threading
{
    public sealed partial class Thread
    {
        // NAOT-LLVM: Mono implements this as an internal call which writes the warning to the JS console. NativeAOT
        // writes it to stderr, which the browser host also sends to the console.
        private static unsafe void WarnAboutBlockingWait(char* stack, int length)
        {
            Internal.Console.Error.Write(new string(stack, 0, length) + Environment.NewLineConst);
        }
    }
}
