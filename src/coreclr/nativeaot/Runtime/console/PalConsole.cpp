// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

//
// The part of the PAL that all consoles share, in place of the mmap-based parts of PalUnix.cpp.
//

#include <sal.h>
#include <string.h>
#include "config.h"
#include "gcenv.h"
#include "gcenv.ee.h"

#include "PalConsole.h"

// The consoles cannot change the protection of heap pages: an inaccessible page is a page that is not committed.
// On consoles with a flat window (see consolewindow.cpp), such a page stays accessible.
_Ret_maybenull_ _Post_writable_byte_size_(size) void* PalVirtualAlloc(uintptr_t size, uint32_t protect)
{
    if (protect != PAGE_READWRITE)
    {
        return NULL;
    }

    void* pMemory = ConsoleReserveMemory(size, 0);
    if (pMemory != NULL && !ConsoleCommitMemory(pMemory, size))
    {
        ConsoleReleaseMemory(pMemory, size);
        return NULL;
    }
    return pMemory;
}

void PalVirtualFree(_In_ void* pAddress, uintptr_t size)
{
    ConsoleReleaseMemory(pAddress, size);
}

UInt32_BOOL PalVirtualProtect(_In_ void* pAddress, uintptr_t size, uint32_t protect)
{
    uint8_t* pPageStart = ALIGN_DOWN((uint8_t*)pAddress, OS_PAGE_SIZE);
    size_t memSize = ALIGN_UP((uint8_t*)pAddress + size, OS_PAGE_SIZE) - pPageStart;

    switch (protect)
    {
    case PAGE_NOACCESS:
        return ConsoleDecommitMemory(pPageStart, memSize);
    case PAGE_READWRITE:
        return ConsoleCommitMemory(pPageStart, memSize);
    default:
        return UInt32_FALSE;
    }
}

int32_t PalConsoleGetModuleFileName(const char** moduleName)
{
    static const char consoleModuleName[] = "ConsoleModule";
    *moduleName = consoleModuleName;
    return (int32_t)strlen(consoleModuleName);
}

// The defaults of the optional per-console hooks, for the consoles whose system knows the stacks of its threads and
// frees their thread-locals. A console that needs them defines them in console/<os>.
__attribute__((weak)) void PalConsoleThreadStarted(size_t stackSize)
{
    (void)stackSize;
}

__attribute__((weak)) void PalConsoleThreadExit()
{
}
