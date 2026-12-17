// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef __PALCONSOLE_H__
#define __PALCONSOLE_H__

// The runtime's PAL on the consoles. PalUnix.cpp calls these hooks where the consoles differ from Unix. The
// shared part is in PalConsole.cpp, and each console implements the rest in console/<os> (next to the GC's
// platform layer in gc/console/<os>, see consoleplatform.h).

#include "consolememory.h"
#include "consoleplatform.h"
#include "consolethread.h"

// Per console.

// Checks that the current thread can run managed code, when it attaches to the runtime, and fails fast if not.
void PalConsoleAttachThread();

// Releases what the console keeps for the current thread, after it was detached from the runtime: its
// thread-locals, if the console emulates them, or its claim on the FPU. Called when the start routine of a thread
// that the runtime or System.Native created returns (PalConsoleDetachCurrentThread). Optional: PalConsole.cpp has
// an empty default for the consoles that keep nothing per thread.
void PalConsoleThreadExit();

// The bounds of the current thread's native stack. A console that cannot ask its system for them can use the size
// that PalConsoleThreadStarted (consolethread.h) recorded.
bool PalConsoleGetStackBounds(void** stackLow, void** stackHigh);

// Shared.

// The name of the module of the runtime: the consoles link a single static image.
int32_t PalConsoleGetModuleFileName(const char** moduleName);

#endif // __PALCONSOLE_H__
