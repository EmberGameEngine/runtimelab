// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef __CONSOLEMEMORY_H__
#define __CONSOLEMEMORY_H__

#include <stdbool.h>
#include <stddef.h>

// The memory window that the GC, the PAL and System.Native share on the consoles, see gcenv.console.cpp.
// Callers must not use memory that is reserved but not committed. On Horizon it is not mapped, but on the
// PSP and the Wii it stays accessible, so using it does not fault. Committed memory is zero.
#ifdef __cplusplus
extern "C"
{
#endif

void* ConsoleReserveMemory(size_t size, size_t alignment);
bool ConsoleReleaseMemory(void* address, size_t size);
bool ConsoleCommitMemory(void* address, size_t size);
bool ConsoleDecommitMemory(void* address, size_t size);

#ifdef __cplusplus
}
#endif

#endif // __CONSOLEMEMORY_H__
