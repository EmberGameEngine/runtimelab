// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// The console platform layer of the PSP, see consoleplatform.h.
//
// The PSP has no MMU. The window is one block of the user partition that the runtime allocates at startup (a flat
// window, see consolewindow.cpp), so committing only marks and zeroes pages, and decommitting only unmarks them:
// the system cannot take them back, and a decommitted page stays accessible.

#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include <pspiofilemgr.h>
#include <pspstdio.h>
#include <pspsysmem.h>
#include <pspthreadman.h>

#include "consoleplatform.h"

static const size_t PageSize = 0x1000;

// The window has 8 MB unless the host sets _nativeaot_memory_size. The PSP has 24 MB of user memory, and 52 MB on
// the later models when PARAM.SFO sets MEMSIZE.
static const size_t DefaultWindowSize = 8 * 1024 * 1024;

// The largest window the bitmaps of the window can describe without wasting the memory of the smallest model.
static const size_t MaxWindowSize = 64 * 1024 * 1024;

// The id of the user partition of the kernel.
static const int UserPartition = 2;

bool ConsolePlatformInitializeWindow(uintptr_t* base, size_t* pageCount)
{
    size_t size = ConsoleGetFlatWindowSize(DefaultWindowSize);
    if (size > MaxWindowSize)
    {
        return false;
    }

    // The blocks of the partition are aligned to 256 bytes, so take a page more to align the window.
    SceUID block = sceKernelAllocPartitionMemory(UserPartition, "NativeAOT", PSP_SMEM_Low, (SceSize)(size + PageSize), NULL);
    if (block < 0)
    {
        return false;
    }

    *base = ((uintptr_t)sceKernelGetBlockHeadAddr(block) + PageSize - 1) & ~(uintptr_t)(PageSize - 1);
    *pageCount = size / PageSize;
    return true;
}

// The window is backed from the start.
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

// The scheduler runs strictly by priority, and sched_yield only lets threads of the same priority run, so sleep.
void ConsolePlatformYield(void)
{
    sceKernelDelayThread(1000);
}

// The PSP has one core.
uint32_t ConsolePlatformProcessorCount(void)
{
    return 1;
}

uint32_t ConsolePlatformCurrentProcessor(void)
{
    return 0;
}

// The PSP has one process; newlib's getpid returns a constant for it.
uint32_t ConsolePlatformProcessId(void)
{
    return (uint32_t)getpid();
}

void ConsolePlatformDebugBreak(void)
{
    __builtin_trap();
}

// PPSSPP logs what is written to the standard streams, and so does PSPLink.
void ConsolePlatformDebugOutput(const char* message, size_t length)
{
    sceIoWrite(sceKernelStderr(), message, (SceSize)length);
}

// The Allegrex has no L2 cache, only 16 KB of data cache; this sizes the first generation budget like the other
// consoles do (a guess that has not been tuned).
size_t ConsolePlatformCacheSize(void)
{
    return 256 * 1024;
}
