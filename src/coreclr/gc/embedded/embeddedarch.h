// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef __EMBEDDEDARCH_H__
#define __EMBEDDEDARCH_H__

// The embedded platforms build the runtime with the ARM model (HOST_ARM) whatever their CPU, because their managed code
// is compiled for linux-arm or armeb, whose layouts the embedded platform's ABI shares. gcenv.base.h includes this on
// the embedded platforms, for the definitions that depend on the real CPU: the MIPS of the PSP and the PowerPC of the
// Wii have no spin-wait hint, and __sync_synchronize emits their full barrier ("sync").
// TODO-LLVM: the embedded platforms whose CPU is not ARM build the runtime with the ARM model; remove once ILC and the
//   LLVM JIT target MIPS32 and PowerPC32. See issue #428.
#if !defined(__arm__)
 #define YieldProcessor()
 #define MemoryBarrier __sync_synchronize
#endif // !__arm__

#endif // __EMBEDDEDARCH_H__
