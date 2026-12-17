// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

//
// The PAL of Horizon (Nintendo 3DS), see PalConsole.h.
//

#include <sal.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/reent.h>
#include "config.h"
#include "gcenv.h"
#include "gcenv.ee.h"

#include "PalConsole.h"

// libctru's headers clash with the runtime's names (its "Thread" type), so declare what is used here.
// HorizonThread mirrors libctru's thread control block ("struct Thread_tag" in its internal.h), which
// holds the thread's stack.
struct HorizonThread
{
    uint32_t handle;
    void (*entrypoint)(void*);
    void* argument;
    int exitCode;
    bool detached;
    bool finished;
    struct _reent reent;
    void* stackTop;
};

extern "C" HorizonThread* threadGetCurrent();
extern "C" uint32_t __ctru_heap;
extern "C" uint32_t __stacksize__;
extern "C" const size_t __tdata_align;

// svcGetProcessorID. Azahar does not implement it and leaves r0 as it was, which then reads as core 0.
static int32_t HorizonGetProcessorId()
{
    register int32_t processorId asm("r0") = 0;
    __asm__ volatile("svc 0x11" : "+r"(processorId) : : "r1", "r2", "r3", "r12", "memory");
    return processorId;
}

void PalConsoleAttachThread()
{
    // The process-wide memory barrier only orders the accesses of the current core (see
    // minipal_memory_barrier_process_wide), so all managed code must run on the application core.
    if (HorizonGetProcessorId() != 0)
    {
        PalPrintFatalError("Managed code can only run on threads of core 0.\n");
        RhFailFast();
    }
}

// libctru knows the stacks of its threads.
void PalConsoleThreadStarted(size_t stackSize)
{
    (void)stackSize;
}

// The thread-locals of Horizon are native, and libctru frees them.
void PalConsoleThreadExit()
{
}

// libctru moves the stack of the main thread to the start of its heap, and puts the stack of other threads
// after their control block (see threadCreate).
bool PalConsoleGetStackBounds(void** stackLow, void** stackHigh)
{
    HorizonThread* thread = threadGetCurrent();
    if (thread == NULL)
    {
        *stackLow = (void*)(uintptr_t)__ctru_heap;
        *stackHigh = (void*)ALIGN_UP((uintptr_t)__ctru_heap + __stacksize__, 8);
    }
    else
    {
        size_t alignment = __tdata_align > 8 ? __tdata_align : 8;
        *stackLow = (uint8_t*)thread + ALIGN_UP(sizeof(HorizonThread), alignment);
        *stackHigh = thread->stackTop;
    }
    return true;
}
