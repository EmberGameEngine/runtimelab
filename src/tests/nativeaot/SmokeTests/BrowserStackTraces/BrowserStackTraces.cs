// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System;
using System.Diagnostics;
using System.Runtime.CompilerServices;
using System.Runtime.ExceptionServices;
using System.Runtime.InteropServices;
using System.Text;

// Exception dispatch and stack traces on the browser, where they come from the JS "Error.prototype.stack" API, under
// host settings which change what that API returns.
public static unsafe class Program
{
    private static int s_failed;
    private static int s_firstChanceExceptions;

    public static int Main()
    {
        AppDomain.CurrentDomain.FirstChanceException += (_, _) => s_firstChanceExceptions++;
        RunScript("globalThis.originalStackTraceLimit = Error.stackTraceLimit;");

        for (int limit = 0; limit <= 5; limit++)
        {
            Run($"{nameof(ThrowAndCatchWithStackTraceLimit)}({limit})", () => ThrowAndCatchWithStackTraceLimit(limit));
        }
        Run(nameof(StackWhichIsNotAString), StackWhichIsNotAString);
        Run(nameof(RethrowKeepsFramesAfterUnknownFrame), RethrowKeepsFramesAfterUnknownFrame);
        Run(nameof(FramesWithoutMetadata), FramesWithoutMetadata);
        Run(nameof(NestedCaptureFromFinalizer), NestedCaptureFromFinalizer);

        // Last, an unhandled exception. The runtime appends the JS frames to its trace (without precise unwinding)
        // before raising the UnhandledException event, which must not throw a second exception.
        int firstChanceExceptions = s_firstChanceExceptions;
        AppDomain.CurrentDomain.UnhandledException += (_, e) =>
        {
            bool passed = e.ExceptionObject is MarkerException && s_firstChanceExceptions == firstChanceExceptions + 1;
            Console.WriteLine($"UnhandledException: {(passed ? "Ok" : $"FAILED, {s_firstChanceExceptions - firstChanceExceptions} first chance exceptions")}");
            if (!passed)
            {
                s_failed++;
            }

            Console.WriteLine(s_failed == 0 ? "All passed" : $"{s_failed} failed");
            Environment.Exit(s_failed == 0 ? 0 : 1);
        };
        ThrowMarker(new MarkerException());
        return 1;
    }

    private static void Run(string name, Func<bool> test)
    {
        bool passed;
        try
        {
            passed = test();
        }
        catch (Exception e)
        {
            Console.WriteLine($"{name}: exception: {e}");
            passed = false;
        }
        finally
        {
            RunScript("Error.stackTraceLimit = globalThis.originalStackTraceLimit; delete Error.prepareStackTrace;");
        }

        Console.WriteLine($"{name}: {(passed ? "Ok" : "FAILED")}");
        if (!passed)
        {
            s_failed++;
        }
    }

    // A short JS stack (Error.stackTraceLimit) may end before the frames of the exception dispatcher. The exception must
    // still reach its handler, and the stack trace APIs must still work.
    private static bool ThrowAndCatchWithStackTraceLimit(int limit)
    {
        var expected = new MarkerException();
        bool caught = false;
        int firstChanceExceptions = s_firstChanceExceptions;

        RunScript($"Error.stackTraceLimit = {limit};");
        try
        {
            ThrowMarker(expected);
        }
        catch (MarkerException e) when (e == expected)
        {
            caught = true;
        }

        _ = new StackTrace().ToString();
        _ = new StackTrace(fNeedFileInfo: true).ToString();
        _ = new StackFrame(0).ToString();
        _ = expected.StackTrace;
        _ = Environment.StackTrace;

        bool restored = RunScriptInt($"Error.stackTraceLimit === {limit} ? 1 : 0") == 1;
        return caught && restored && s_firstChanceExceptions == firstChanceExceptions + 1;
    }

    // "Error.prepareStackTrace" can make "stack" something other than a string.
    private static bool StackWhichIsNotAString()
    {
        var expected = new MarkerException();
        bool caught = false;

        RunScript("Error.prepareStackTrace = () => 42;");
        try
        {
            ThrowMarker(expected);
        }
        catch (MarkerException e) when (e == expected)
        {
            caught = true;
        }

        _ = new StackTrace().ToString();
        _ = expected.StackTrace;
        return caught;
    }

    // An unknown frame is encoded with zeros, which must not end the trace when it is restored for a rethrow.
    private static bool RethrowKeepsFramesAfterUnknownFrame()
    {
#if PRECISE_UNWIND
        // Precise unwinding does not use JS stacks for exceptions.
        return true;
#else
        // Report the stack with an unknown WASM frame (one without a function index or offset) of our module inserted
        // before the frame of ThrowMarker, so that it is the first frame of the exception's trace. The frame is found by
        // its function index, which the function table gives for a function pointer.
        nint throwMarker = (nint)(delegate*<MarkerException, void>)&ThrowMarker;
        RunScript($$"""
            globalThis.unknownFrameInserted = 0;
            const throwMarkerFrame = "wasm-function[" + wasmTable.get({{throwMarker}}).name + "]";
            Error.prepareStackTrace = (error, callSites) => {
                const frames = callSites.map(callSite => "    at " + callSite.toString());
                const index = frames.findIndex(frame => frame.includes(throwMarkerFrame));
                if (index >= 0) {
                    const frame = frames[index];
                    const prefix = frame.slice(0, frame.indexOf("wasm-function["));
                    frames.splice(index, 0, prefix + "wasm-function[unknown]:0x0");
                    globalThis.unknownFrameInserted = 1;
                }
                return "Error\n" + frames.join("\n");
            };
            """);

        ExceptionDispatchInfo edi;
        try
        {
            ThrowMarker(new MarkerException());
            return false;
        }
        catch (MarkerException e)
        {
            edi = ExceptionDispatchInfo.Capture(e);
        }
        RunScript("delete Error.prepareStackTrace;");
        if (RunScriptInt("globalThis.unknownFrameInserted") != 1)
        {
            Console.WriteLine("The unknown frame was not inserted");
            return false;
        }

        try
        {
            edi.Throw();
            return false;
        }
        catch (MarkerException e)
        {
            string trace = e.StackTrace ?? "";
            bool hasOriginalFrames = trace.Contains(nameof(ThrowMarker));
            bool hasBoundary = trace.Contains("--- End of stack trace from previous location ---");
            if (!hasOriginalFrames || !hasBoundary)
            {
                Console.WriteLine(trace);
            }
            return hasOriginalFrames && hasBoundary;
        }
#endif
    }

    // Generated frames without metadata (delegate thunks) around a visible frame: the trace has the visible frames, and
    // building it throws nothing. (The unhandled exception at the end of Main covers a frame without a stack trace IP.)
    private static bool FramesWithoutMetadata()
    {
        var expected = new MarkerException();
        int firstChanceExceptions = s_firstChanceExceptions;
        Action<MarkerException> thrower = ThrowMarker;
        Action<Action<MarkerException>, MarkerException> visible = CallVisible;
        try
        {
            visible(thrower, expected);
            return false;
        }
        catch (MarkerException e) when (e == expected)
        {
        }

        string trace = expected.StackTrace ?? "";
        bool hasFrames = trace.Contains(nameof(ThrowMarker)) && trace.Contains(nameof(CallVisible));
        if (!hasFrames)
        {
            Console.WriteLine(trace);
        }
        return hasFrames && s_firstChanceExceptions == firstChanceExceptions + 1;
    }

    // A finalizer which runs during the allocation in the middle of a stack trace capture (single-threaded hosts
    // without a finalization scheduler run finalizers synchronously) and captures a stack trace of its own.
    private static bool NestedCaptureFromFinalizer()
    {
#if PRECISE_UNWIND
        // Precise unwinding does not capture JS stacks.
        return true;
#else
        // The finalizer has to see the frame of the outer capture, below the GC's.
        RunScript("Error.stackTraceLimit = 200;");
        for (int i = 0; i < 100_000 && CapturingFinalizer.Nested == 0; i++)
        {
            CapturingFinalizer.Create();
            _ = new StackTrace();
        }

        Console.WriteLine($"Nested captures: {CapturingFinalizer.Nested}, finalizer captures: {CapturingFinalizer.Captures}");
        return CapturingFinalizer.Nested > 0;
#endif
    }

    private sealed class CapturingFinalizer
    {
        public static int Captures;
        public static int Nested;

        [MethodImpl(MethodImplOptions.NoInlining)]
        public static void Create() => _ = new CapturingFinalizer();

        ~CapturingFinalizer()
        {
            string trace = new StackTrace().ToString();
            Captures++;
            if (trace.Contains("CaptureBrowserStackTrace"))
            {
                Nested++;
            }
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void CallVisible(Action<MarkerException> thrower, MarkerException exception) => thrower(exception);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void ThrowMarker(MarkerException exception) => throw exception;

    private sealed class MarkerException : Exception;

    private static void RunScript(string script)
    {
        byte[] bytes = Encoding.UTF8.GetBytes(script + "\0");
        fixed (byte* pScript = bytes)
            emscripten_run_script(pScript);
    }

    private static int RunScriptInt(string script)
    {
        byte[] bytes = Encoding.UTF8.GetBytes(script + "\0");
        fixed (byte* pScript = bytes)
            return emscripten_run_script_int(pScript);
    }

    [DllImport("*")]
    private static extern void emscripten_run_script(byte* script);

    [DllImport("*")]
    private static extern int emscripten_run_script_int(byte* script);
}
