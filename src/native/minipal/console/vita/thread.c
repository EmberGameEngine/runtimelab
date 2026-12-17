// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include <psp2/kernel/threadmgr.h>

#include "../minipalconsole.h"

size_t minipal_console_get_current_thread_id(void)
{
    return (size_t)sceKernelGetThreadId();
}
