// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// NAOT-LLVM: an Emscripten library which the build integration links into every threaded browser build
// (WasmEnableThreads). It adapts Emscripten's pool of web workers, which host the threads, to Main running on the
// browser's main thread.
//
// A browser starts a web worker only once the main thread returns to its event loop. Main can wait on the main thread
// (for a thread, a task, a lock), so the threads it waits for need workers which have loaded already ("PTHREAD_POOL_SIZE",
// see "WasmPThreadPoolInitialSize" in Microsoft.NETCore.Native.targets). While the main thread waits, it does run the
// calls which other threads proxy to it, such as the creation of a thread.

addToLibrary({
    // A thread which ended gives its worker back to the pool on the main thread. Emscripten posts that as a message,
    // which the main thread only handles from its event loop: while Main waits, the worker of every thread which ended
    // stays taken. It is proxied instead, so the main thread also takes the worker back while it waits. Like a join,
    // which frees the thread's data as soon as the thread said it ended, the worker may still be returning from the
    // thread's entry point: it runs the next thread after that.
    // Every threaded build links this function, which includes the rest of the library.
    _emscripten_thread_cleanup__deps: ['$cleanupThread', '$naotCleanupThreadOnMainThread', '$NAOT_THREADS', '$naotSetWorkerScript'],
    _emscripten_thread_cleanup: (thread) => {
        if (!ENVIRONMENT_IS_PTHREAD) cleanupThread(thread);
        else naotCleanupThreadOnMainThread(thread);
    },
    $naotCleanupThreadOnMainThread__proxy: 'async',
    $naotCleanupThreadOnMainThread__deps: ['$cleanupThread'],
    $naotCleanupThreadOnMainThread: (thread) => cleanupThread(thread),

    // Emscripten starts a thread on a worker which has not loaded if there is no other, and the thread then runs once
    // that worker loads: never, while Main waits for it. A thread which has no loaded worker waits for one instead, and
    // starts on the first which loads or which a thread that ended gives back.
    $spawnThread__deps: ['$NAOT_THREADS'],
    $spawnThread: (threadParams) => {
        const worker = NAOT_THREADS.takeLoadedWorker();
        if (worker) {
            NAOT_THREADS.run(worker, threadParams);
        } else {
            NAOT_THREADS.pendingThreads.push(threadParams);
            NAOT_THREADS.warnAboutPendingThread();
        }
        NAOT_THREADS.keepWorkersLoading();
        return 0;
    },

    // A worker loads the module from the URL that it was loaded from, rather than from its name in the build, which a
    // host can serve under another name (with a fingerprint, say). It is set before the pool's workers are created.
    // (Its definition comes before the postsets, which run in order.)
    $PThread__postset: "if (!ENVIRONMENT_IS_PTHREAD) naotSetWorkerScript(); PThread.init();",
    $naotSetWorkerScript: () => {
        if (!_scriptName) return;
#if ENVIRONMENT_MAY_BE_NODE
        // NodeJS takes the module of a worker as a path or a URL object, not as a URL string.
        if (ENVIRONMENT_IS_NODE && _scriptName.startsWith('file:')) {
            Module['mainScriptUrlOrBlob'] ??= require('node:url').fileURLToPath(_scriptName);
            return;
        }
#endif
        Module['mainScriptUrlOrBlob'] ??= _scriptName;
    },

    $NAOT_THREADS__deps: ['$PThread'],
    $NAOT_THREADS__postset: 'if (!ENVIRONMENT_IS_PTHREAD) NAOT_THREADS.init();',
    $NAOT_THREADS: {
        pendingThreads: [],
        warnedAboutPendingThread: false,

        init() {
            const loadWasmModuleToWorker = PThread.loadWasmModuleToWorker;
            PThread.loadWasmModuleToWorker = (worker) => loadWasmModuleToWorker(worker).then((loadedWorker) => {
                worker.naotLoaded = true;
                NAOT_THREADS.startPendingThreads();
                return loadedWorker;
            });
            const returnWorkerToPool = PThread.returnWorkerToPool;
            PThread.returnWorkerToPool = (worker) => {
                returnWorkerToPool(worker);
                NAOT_THREADS.startPendingThreads();
            };
        },

        takeLoadedWorker() {
            const workers = PThread.unusedWorkers;
            const index = workers.findIndex((worker) => worker.naotLoaded);
            return index < 0 ? undefined : workers.splice(index, 1)[0];
        },

        startPendingThreads() {
            while (NAOT_THREADS.pendingThreads.length > 0) {
                const worker = NAOT_THREADS.takeLoadedWorker();
                if (!worker) break;
                NAOT_THREADS.run(worker, NAOT_THREADS.pendingThreads.shift());
            }
        },

        // Emscripten's "spawnThread", once it has a worker.
        run(worker, threadParams) {
            PThread.pthreads[threadParams.pthread_ptr] = worker;
            worker.pthread_ptr = threadParams.pthread_ptr;
            worker.postMessage({
                cmd: {{{ CMD_RUN }}},
                start_routine: threadParams.startRoutine,
                arg: threadParams.arg,
                pthread_ptr: threadParams.pthread_ptr,
            }, threadParams.transferList);
        },

        // Like the threads of the Mono runtime, the pool keeps workers loading for the next threads
        // ("pthreadPoolUnusedSize" of the dotnet.js config, 1 by default), and one for each thread which waits for a
        // worker. They load once the main thread returns to its event loop.
        keepWorkersLoading() {
            const config = typeof dotnetInternals == 'object' ? dotnetInternals?.[2] : undefined;
            const unusedSize = (config?.pthreadPoolUnusedSize ?? 1) + NAOT_THREADS.pendingThreads.length;
            while (PThread.unusedWorkers.length < unusedSize) {
                PThread.loadWasmModuleToWorker(PThread.allocateUnusedWorker());
            }
        },

        warnAboutPendingThread() {
            if (NAOT_THREADS.warnedAboutPendingThread) return;
            NAOT_THREADS.warnedAboutPendingThread = true;
            err(`A thread waits for a web worker: it starts once another thread ends or the main thread returns to its event loop, ` +
                `which loads more workers. To load more workers before Main runs, set the "pthreadPoolInitialSize" of the dotnet.js config ` +
                `or WasmPThreadPoolInitialSize. Running threads: ${Object.keys(PThread.pthreads).length}.`);
        },
    },
});
