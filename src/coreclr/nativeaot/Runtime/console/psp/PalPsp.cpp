// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

//
// The PAL of the PSP, see PalConsole.h.
//

#include <sal.h>
#include <stddef.h>
#include <stdint.h>
#include "config.h"
#include "gcenv.h"
#include "gcenv.ee.h"

#include <pspthreadman.h>

#include "PalConsole.h"

// The PSP has one core, so every thread can run managed code.
void PalConsoleAttachThread()
{
}

// The PSP knows the stacks of its threads.
void PalConsoleThreadStarted(size_t stackSize)
{
    (void)stackSize;
}

// The thread-locals of the PSP are native, and the system frees them.
void PalConsoleThreadExit()
{
}

bool PalConsoleGetStackBounds(void** stackLow, void** stackHigh)
{
    SceKernelThreadInfo info;
    info.size = sizeof(info);
    if (sceKernelReferThreadStatus(sceKernelGetThreadId(), &info) < 0)
    {
        return false;
    }

    *stackLow = info.stack;
    *stackHigh = (uint8_t*)info.stack + info.stackSize;
    return true;
}
