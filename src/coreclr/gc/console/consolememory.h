// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef __CONSOLEMEMORY_H__
#define __CONSOLEMEMORY_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The memory window that the GC, the PAL and System.Native share on the consoles, see consolewindow.cpp.
// Callers must not use memory that is reserved but not committed: on Horizon it is not mapped, and elsewhere it
// may stay accessible, so a use does not fault. Committed memory is zero.
#ifdef __cplusplus
extern "C"
{
#endif

// Called once by the GC's initialization, before any other function here.
bool ConsoleInitializeWindow(void);
size_t ConsoleGetWindowSize(void);
uintptr_t ConsoleGetWindowEnd(void);

void* ConsoleReserveMemory(size_t size, size_t alignment);
bool ConsoleReleaseMemory(void* address, size_t size);
bool ConsoleCommitMemory(void* address, size_t size);
bool ConsoleDecommitMemory(void* address, size_t size);

#ifdef __cplusplus
}
#endif

#endif // __CONSOLEMEMORY_H__
