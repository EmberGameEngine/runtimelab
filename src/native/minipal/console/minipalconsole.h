// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef HAVE_MINIPAL_CONSOLE_H
#define HAVE_MINIPAL_CONSOLE_H

#include <stdbool.h>
#include <stddef.h>

// The parts of minipal that differ on the consoles (TARGET_CONSOLE). The upstream files call these from one
// branch each. The shared implementations are in this directory, and each console adds its own in
// console/<os>, which the build picks by CLR_CMAKE_TARGET_OS. A console that has its own barrier.c replaces
// console/barrier.c.

#ifdef __cplusplus
extern "C"
{
#endif

// The id of the current thread (minipal_get_current_thread_id_no_cache).
size_t minipal_console_get_current_thread_id(void);

// The process-wide memory barrier (minipal_memory_barrier_process_wide) and its initialization.
bool minipal_console_initialize_memory_barrier(void);
void minipal_console_memory_barrier(void);

#ifdef __cplusplus
}
#endif

#endif // HAVE_MINIPAL_CONSOLE_H
