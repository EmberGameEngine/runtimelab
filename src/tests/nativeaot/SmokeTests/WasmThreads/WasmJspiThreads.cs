// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System;
using System.Diagnostics;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;

// Blocking waits of the browser's main thread on a threaded build with JSPI ("WasmEnableJspi"): a wait suspends and
// returns to the event loop, which creates and loads the web workers of new threads. The project preloads only two
// workers, so the tests which need more threads at once pass only if the main thread lets the browser load workers
// while it waits. Without JSPI, the test hangs in a browser (NodeJS loads workers without the event loop).
public static unsafe class Program
{
    private const int TimeoutMs = 30_000;

    public static int Main()
    {
        // The thread pool starts threads for queued work right away up to its minimum, instead of slowly injecting them.
        // Its maximum on the browser is 10 threads unless the machine has more processors, so raise it first.
        int maxThreads = Math.Max(16, Environment.ProcessorCount);
        if (!ThreadPool.SetMaxThreads(maxThreads, maxThreads) || !ThreadPool.SetMinThreads(16, 16))
        {
            Console.WriteLine("Failed to set the thread pool's thread counts");
            return 1;
        }

        Run(nameof(ThreadPoolBurst), ThreadPoolBurst);
        Run(nameof(ThreadsBeyondPreloadedWorkers), ThreadsBeyondPreloadedWorkers);
        Run(nameof(ManualResetEventSetByThread), ManualResetEventSetByThread);
        Run(nameof(MonitorWaitPulsedByThread), MonitorWaitPulsedByThread);
        Run(nameof(ContendedLocks), ContendedLocks);
        Run(nameof(Timeouts), Timeouts);
        Run(nameof(AsyncMethodWaitedSynchronously), AsyncMethodWaitedSynchronously);
        Run(nameof(CallbackWhileMainWaits), CallbackWhileMainWaits);

        Console.WriteLine("All passed");
        return 100;
    }

    private static void Run(string name, Func<bool> test)
    {
        Stopwatch watch = Stopwatch.StartNew();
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

        Console.WriteLine($"{name}: {(passed ? "Ok" : "FAILED")} ({watch.ElapsedMilliseconds} ms)");
        if (!passed)
        {
            // The threads of a failed test may still wait for workers, so the next tests could hang.
            Environment.Exit(1);
        }
    }

    // Sixteen thread pool work items that all wait for each other, so the pool needs sixteen threads at once.
    private static bool ThreadPoolBurst()
    {
        const int Count = 16;
        using Barrier barrier = new(Count);
        Task<bool>[] tasks = new Task<bool>[Count];
        for (int i = 0; i < Count; i++)
        {
            tasks[i] = Task.Run(() => barrier.SignalAndWait(TimeoutMs));
        }

        Task<bool[]> all = Task.WhenAll(tasks);
        return all.Wait(TimeoutMs) && Array.TrueForAll(all.Result, signaled => signaled);
    }

    // Threads that all run at once, started and joined from the main thread.
    private static bool ThreadsBeyondPreloadedWorkers()
    {
        const int Count = 8;
        using Barrier barrier = new(Count);
        Thread[] threads = new Thread[Count];
        int signaled = 0;
        for (int i = 0; i < Count; i++)
        {
            threads[i] = new Thread(() =>
            {
                if (barrier.SignalAndWait(TimeoutMs))
                {
                    Interlocked.Increment(ref signaled);
                }
            });
            threads[i].Start();
        }

        foreach (Thread thread in threads)
        {
            if (!thread.Join(TimeoutMs))
            {
                return false;
            }
        }
        return signaled == Count;
    }

    private static bool ManualResetEventSetByThread()
    {
        using ManualResetEvent set = new(false);
        Thread thread = new(() =>
        {
            Thread.Sleep(20);
            set.Set();
        });
        thread.Start();
        bool result = set.WaitOne(TimeoutMs);
        return thread.Join(TimeoutMs) && result;
    }

    private static bool MonitorWaitPulsedByThread()
    {
        object gate = new();
        bool ready = false;
        Thread thread;
        lock (gate)
        {
            thread = new Thread(() =>
            {
                lock (gate)
                {
                    ready = true;
                    Monitor.Pulse(gate);
                }
            });
            thread.Start();

            while (!ready)
            {
                if (!Monitor.Wait(gate, TimeoutMs))
                {
                    return false;
                }
            }
        }
        return thread.Join(TimeoutMs);
    }

    // The main thread enters a "lock" statement on an object and a Lock while a thread holds them.
    private static bool ContendedLocks()
    {
        object monitor = new();
        Lock lck = new();
        using ManualResetEvent held = new(false);
        Thread thread = new(() =>
        {
            lock (monitor)
            {
                lock (lck)
                {
                    held.Set();
                    Thread.Sleep(50);
                }
            }
        });
        thread.Start();
        if (!held.WaitOne(TimeoutMs))
        {
            return false;
        }

        Stopwatch watch = Stopwatch.StartNew();
        lock (monitor)
        {
            lock (lck)
            {
            }
        }
        return thread.Join(TimeoutMs) && watch.ElapsedMilliseconds >= 20;
    }

    private static bool Timeouts()
    {
        Stopwatch watch = Stopwatch.StartNew();
        Thread.Sleep(30);
        if (watch.ElapsedMilliseconds < 25)
        {
            Console.WriteLine($"Thread.Sleep(30) returned after {watch.ElapsedMilliseconds} ms");
            return false;
        }

        using ManualResetEvent never = new(false);
        watch.Restart();
        if (never.WaitOne(30) || watch.ElapsedMilliseconds < 25)
        {
            Console.WriteLine($"WaitOne(30) returned after {watch.ElapsedMilliseconds} ms");
            return false;
        }

        watch.Restart();
        if (new TaskCompletionSource().Task.Wait(30) || watch.ElapsedMilliseconds < 25)
        {
            Console.WriteLine($"Task.Wait(30) returned after {watch.ElapsedMilliseconds} ms");
            return false;
        }

        Thread waiting = new(() => never.WaitOne(TimeoutMs));
        waiting.Start();
        watch.Restart();
        bool joined = waiting.Join(30);
        never.Set();
        return !joined && watch.ElapsedMilliseconds >= 25 && waiting.Join(TimeoutMs);
    }

    private static bool AsyncMethodWaitedSynchronously()
    {
        return SumLaterAsync(10).GetAwaiter().GetResult() == 45;

        static async Task<int> SumLaterAsync(int count)
        {
            int sum = 0;
            for (int i = 0; i < count; i++)
            {
                await Task.Delay(1);
                sum += i;
            }
            return sum;
        }
    }

    private static readonly object s_heldByMain = new();
    private static int s_callbackResult;

    // While Main waits, the event loop calls into the application on top of the suspended stack. That code runs on the
    // main thread too: it cannot enter the lock that Main holds as a recursive acquisition (1), and cannot wait (2).
    private static bool CallbackWhileMainWaits()
    {
        lock (s_heldByMain)
        {
            fixed (byte* script = "setTimeout(() => Module['_naot_jspi_callback'](), 0)\0"u8)
            {
                emscripten_run_script(script);
            }

            // The main thread waits, so the event loop runs the timer.
            for (int i = 0; i < 100 && Volatile.Read(ref s_callbackResult) == 0; i++)
            {
                Thread.Sleep(10);
            }
        }

        if (s_callbackResult != 7)
        {
            Console.WriteLine($"Callback result: {s_callbackResult}");
            return false;
        }
        return true;
    }

    [UnmanagedCallersOnly(EntryPoint = "naot_jspi_callback")]
    private static void Callback()
    {
        int result = 4;
        try
        {
            lock (s_heldByMain)
            {
            }
        }
        catch (LockRecursionException)
        {
            result |= 1;
        }

        try
        {
            Thread.Sleep(1);
        }
        catch (PlatformNotSupportedException)
        {
            result |= 2;
        }

        Volatile.Write(ref s_callbackResult, result);
    }

    [DllImport("*")]
    private static extern void emscripten_run_script(byte* script);
}
