// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef __CONSOLETHREAD_H__
#define __CONSOLETHREAD_H__

#include <stddef.h>
#include <time.h>

// Threading settings that the runtime (PalUnix.cpp) and System.Native (pal_console.c) share on the consoles.

// The clock on which pthread_cond_timedwait measures the deadlines of the conditions that the runtime and
// System.Native create. The toolchain file of a console whose pthreads always wait on CLOCK_REALTIME, whatever
// pthread_condattr_setclock was given (pthread-embedded), defines it as CLOCK_REALTIME.
#ifndef CONSOLE_COND_CLOCK
#define CONSOLE_COND_CLOCK CLOCK_MONOTONIC
#endif

// The stack size of the threads that the runtime and System.Native create when no size is given. The default
// stack of the consoles' pthreads (32 KB on newlib) is too small for the GC and for managed code.
#define CONSOLE_DEFAULT_STACK_SIZE (256 * 1024)

#ifdef __cplusplus
extern "C"
{
#endif

// Called first on a thread that the runtime or System.Native created, with the size of the stack that it asked
// for. A console that cannot ask its system for the bounds of a stack (PalConsoleGetStackBounds) records the size
// here, since only the creator of the thread knows it. Optional per console: PalConsole.cpp has an empty default
// for the consoles whose system knows the stacks of its threads.
void PalConsoleThreadStarted(size_t stackSize);

// Detaches the current thread from the runtime, if it was attached. The consoles do not run the destructors of
// thread locals, which detach a thread on other Unix systems, so System.Native calls this when the start routine
// of a thread that it created returns.
void PalConsoleDetachCurrentThread(void);

#ifdef __cplusplus
}
#endif

#endif // __CONSOLETHREAD_H__
