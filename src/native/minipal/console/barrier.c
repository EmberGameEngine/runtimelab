// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// The process-wide memory barrier of the consoles where all managed code runs on one core: that core sees its own
// accesses in order, and another thread can only observe them after a context switch, so ordering them here is
// enough. A console that runs managed code on several cores has its own barrier.c.

#include "minipalconsole.h"

bool minipal_console_initialize_memory_barrier(void)
{
    return true;
}

void minipal_console_memory_barrier(void)
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}
