// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef __CONSOLEPLATFORM_H__
#define __CONSOLEPLATFORM_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The part of the consoles' OS layer that differs per console. Each console implements all of it in
// gc/console/<os>/, which the build picks by CLR_CMAKE_TARGET_OS, and a console that misses a function fails to
// link. The GC (gcenv.console.cpp, consolewindow.cpp), the runtime's PAL (PalUnix.cpp, Runtime/console) and
// System.Native (pal_console.c) all build on it.
#ifdef __cplusplus
extern "C"
{
#endif

// The memory window (see consolewindow.cpp).

// Finds or allocates the window at startup: its first address, page aligned, and its size in pages.
bool ConsolePlatformInitializeWindow(uintptr_t* base, size_t* pageCount);

// Maps (commits) or unmaps (decommits) pages of the window. A console that backs the whole window when it
// allocates it (a "flat" window) has nothing to do here. The caller zeroes the pages that it commits.
bool ConsolePlatformMapPages(uintptr_t address, size_t size, bool map);

// The memory that the process can commit, and how much of it is in use. Consoles with a flat window report the
// window, see ConsoleGetWindowCommitValues.
void ConsolePlatformGetCommitValues(uint64_t* limit, uint64_t* used);

// Threads.

// Sleeps for at least the given time.
void ConsolePlatformSleep(uint32_t milliseconds);

// Gives up the processor so that every other ready thread can run, also one of a lower priority. The consoles
// schedule strictly by priority, and a thread that waits for a lock owned by a lower priority thread would
// otherwise spin forever. A zero sleep or sched_yield only lets threads of the same priority run, so this
// usually sleeps for about 1 ms.
void ConsolePlatformYield(void);

// The number of processors that run managed code, and the one that the current thread runs on.
uint32_t ConsolePlatformProcessorCount(void);
uint32_t ConsolePlatformCurrentProcessor(void);

// The process.

uint32_t ConsolePlatformProcessId(void);

// Stops in the debugger, or ends the process.
void ConsolePlatformDebugBreak(void);

// Writes a message where a developer can read it (the debugger or the system log), besides standard error,
// which goes nowhere on most consoles.
void ConsolePlatformDebugOutput(const char* message, size_t length);

// The size of the largest cache of a processor, which sizes the first generation of the GC.
size_t ConsolePlatformCacheSize(void);

// Helpers for the implementations.

// Commit values for a flat window: the window is all the memory the runtime can use, and its committed pages are
// in use.
void ConsoleGetWindowCommitValues(uint64_t* limit, uint64_t* used);

// The size of a flat window: _nativeaot_memory_size if the host defines it (like newlib's
// _newlib_heap_size_user), or else the given default. The result is rounded up so that the window is a whole
// number of bitmap words.
size_t ConsoleGetFlatWindowSize(size_t defaultSize);

#ifdef __cplusplus
}
#endif

#endif // __CONSOLEPLATFORM_H__
