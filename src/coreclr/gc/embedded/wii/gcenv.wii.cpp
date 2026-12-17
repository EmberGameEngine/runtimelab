// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// The embedded platform platform layer of the Wii and the GameCube, see embeddedplatform.h.
//
// The window is one block that the runtime allocates at startup (a flat window, see embeddedwindow.cpp), so
// committing only marks and zeroes pages, and decommitting only unmarks them: the system cannot take them back,
// and a decommitted page stays accessible. The block is one that the host places (_nativeaot_memory_reserve), or
// else one that newlib allocates from the heap of libogc, which spans the MEM1 and MEM2 arenas.

#include <malloc.h>
#include <stdint.h>
#include <time.h>

#include <ogc/system.h>

#include "embeddedplatform.h"

static const size_t PageSize = 0x1000;

// The Wii has 24 MB of MEM1 and 64 MB of MEM2, shared with the code, the stacks and the libraries.
static const size_t DefaultWindowSize = 16 * 1024 * 1024;

// The largest window that the host can ask for through _nativeaot_memory_size. This is a guess that only has to be
// larger than what the Wii has to give.
static const size_t MaxWindowSize = 64 * 1024 * 1024;

// The host can place the window itself, aligned to the alignment it is given. newlib's heap moves on to MEM2 for
// good once MEM1 cannot take a request, so a window from newlib would leave the rest of MEM1 unused; a host can
// take it off the top of an arena instead, where the heap does not reach.
extern "C" __attribute__((weak)) void* _nativeaot_memory_reserve(size_t size, size_t alignment);

bool EmbeddedPlatformInitializeWindow(uintptr_t* base, size_t* pageCount)
{
    size_t size = EmbeddedGetFlatWindowSize(DefaultWindowSize);
    if (size > MaxWindowSize)
    {
        return false;
    }

    void* window = &_nativeaot_memory_reserve != nullptr ? _nativeaot_memory_reserve(size, PageSize) : memalign(PageSize, size);
    if (window == nullptr)
    {
        return false;
    }

    *base = (uintptr_t)window;
    *pageCount = size / PageSize;
    return true;
}

// The window is backed from the start.
bool EmbeddedPlatformMapPages(uintptr_t address, size_t size, bool map)
{
    (void)address;
    (void)size;
    (void)map;
    return true;
}

// The memory that the runtime can use is the window, whatever the rest of the system has free.
void EmbeddedPlatformGetCommitValues(uint64_t* limit, uint64_t* used)
{
    EmbeddedGetWindowCommitValues(limit, used);
}

void EmbeddedPlatformSleep(uint32_t milliseconds)
{
    timespec duration = { (time_t)(milliseconds / 1000), (long)(milliseconds % 1000) * 1000000 };
    nanosleep(&duration, nullptr);
}

// The scheduler runs strictly by priority, and sched_yield only lets threads of the same priority run, so sleep.
void EmbeddedPlatformYield(void)
{
    EmbeddedPlatformSleep(1);
}

// The Wii has one core.
uint32_t EmbeddedPlatformProcessorCount(void)
{
    return 1;
}

uint32_t EmbeddedPlatformCurrentProcessor(void)
{
    return 0;
}

// The Wii has one process and no id for it: newlib's getpid fails.
uint32_t EmbeddedPlatformProcessId(void)
{
    return 1;
}

void EmbeddedPlatformDebugBreak(void)
{
    __builtin_trap();
}

// Dolphin shows what is written to its OSReport UART. SYS_Report writes nothing on a retail console.
void EmbeddedPlatformDebugOutput(const char* message, size_t length)
{
    SYS_Report("%.*s", (int)length, message);
}

// The L2 cache of the Broadway.
size_t EmbeddedPlatformCacheSize(void)
{
    return 256 * 1024;
}
