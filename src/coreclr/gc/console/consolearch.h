// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef __CONSOLEARCH_H__
#define __CONSOLEARCH_H__

// The consoles build the runtime with the ARM model (HOST_ARM) whatever their CPU, because their managed code is
// compiled for linux-arm or armeb, whose layouts the console's ABI shares. gcenv.base.h includes this on the
// consoles, for the definitions that depend on the real CPU: the MIPS of the PSP and the PowerPC of the Wii have
// no spin-wait hint, and __sync_synchronize emits their full barrier ("sync").
#if !defined(__arm__)
 #define YieldProcessor()
 #define MemoryBarrier __sync_synchronize
#endif // !__arm__

#endif // __CONSOLEARCH_H__
