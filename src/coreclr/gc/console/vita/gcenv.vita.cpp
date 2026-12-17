// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// The console platform layer of the PS Vita, see consoleplatform.h.

#include <stdint.h>
#include <stddef.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

#include "consoleplatform.h"

// The size of the window if the host does not set _nativeaot_memory_size.
static const size_t DefaultWindowSize = 64 * 1024 * 1024;

// The PS Vita cannot map memory at a chosen address, and it backs a memory block when it allocates it. The
// window is one memory block that the runtime allocates at startup (a flat window, see consolewindow.cpp), so
// committing only marks and zeroes pages, and decommitting only unmarks them: the system cannot take them
// back. A decommitted page stays accessible, and keeps what was written to it, for example by a stack
// overflow into a guard page.
bool ConsolePlatformInitializeWindow(uintptr_t* base, size_t* pageCount)
{
    static const size_t PageSize = 0x1000;

    size_t size = ConsoleGetFlatWindowSize(DefaultWindowSize);
    SceUID block = sceKernelAllocMemBlock("NativeAOT", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, (SceSize)size, nullptr);
    void* blockBase;
    if (block < 0 || sceKernelGetMemBlockBase(block, &blockBase) < 0)
    {
        static const char message[] =
            "The NativeAOT runtime could not allocate its memory block: set _nativeaot_memory_size to a smaller size.\n";
        ConsolePlatformDebugOutput(message, sizeof(message) - 1);
        return false;
    }

    *base = (uintptr_t)blockBase;
    *pageCount = size / PageSize;
    return true;
}

bool ConsolePlatformMapPages(uintptr_t address, size_t size, bool map)
{
    (void)address;
    (void)size;
    (void)map;
    return true;
}

// The memory that the runtime can use is the window, whatever the rest of the system has free.
void ConsolePlatformGetCommitValues(uint64_t* limit, uint64_t* used)
{
    ConsoleGetWindowCommitValues(limit, used);
}

void ConsolePlatformSleep(uint32_t milliseconds)
{
    sceKernelDelayThread((SceUInt)milliseconds * 1000);
}

// The scheduler is strictly by priority, and sched_yield does not reliably give the processor to threads of a
// lower priority. A 1 ms sleep does.
void ConsolePlatformYield(void)
{
    sceKernelDelayThread(1000);
}

// The fourth core is the system's.
uint32_t ConsolePlatformProcessorCount(void)
{
    return 3;
}

uint32_t ConsolePlatformCurrentProcessor(void)
{
    return (uint32_t)sceKernelGetCpuId();
}

// The kernel's id of the process, rather than newlib's getpid.
uint32_t ConsolePlatformProcessId(void)
{
    return (uint32_t)sceKernelGetProcessId();
}

// A trap stops in an attached debugger, and ends the process otherwise.
void ConsolePlatformDebugBreak(void)
{
    __builtin_trap();
}

// The standard streams go nowhere unless a debugger is attached; the system log has this.
void ConsolePlatformDebugOutput(const char* message, size_t length)
{
    sceClibPrintf("%.*s", (int)length, message);
}

// The system does not report its cache sizes. This is a guess, not a measured value: it makes the first generation
// budget 256 KB.
size_t ConsolePlatformCacheSize(void)
{
    return 512 * 1024;
}
