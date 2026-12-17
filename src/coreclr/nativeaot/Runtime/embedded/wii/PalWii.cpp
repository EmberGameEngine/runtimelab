// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

//
// The PAL of the Wii and the GameCube, see PalEmbedded.h.
//
// libogc has no stack bounds of its threads, no TLS and no thread-exit hooks, so this file finds the stack of a
// thread from its frames, emulates the thread-locals (-femulated-tls) over the user field of the libogc thread, and
// runs their destructors where a thread exits.
//

#include <sal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "config.h"
#include "gcenv.h"
#include "gcenv.ee.h"

#include <ogc/libversion.h>
#include <tuxedo/thread.h>

#include "PalEmbedded.h"

// The one core runs every thread that attaches.
void PalEmbeddedAttachThread()
{
}

// TODO-LLVM: detaches threads from a start trampoline because the C library never runs thread-local destructors; remove
//   once the PAL has a thread-exit notification that does not need them. See issue #429.
// Thread-locals are emulated on the Wii: r2 is the small data base and libogc sets up no TLS block. libgcc's
// __emutls_get_address and __cxa_thread_atexit need pthread keys, which libogc does not implement
// (pthread_key_create returns ENOSYS), so this keeps the variables of each thread, and the destructors that
// __cxa_thread_atexit registers, in the user field of its libogc thread. The host and other libraries must not use
// that field.
struct EmuTlsObject
{
    size_t size;
    size_t align;
    uintptr_t index;
    const void* initialValue;
};

struct ThreadDestructor
{
    ThreadDestructor* next;
    void (*destructor)(void*);
    void* object;
};

struct EmuTlsBlock
{
    ThreadDestructor* destructors;
    // The size of the stack that the runtime asked for when it created the thread, or 0 (see
    // PalEmbeddedThreadStarted).
    size_t stackSize;
    uintptr_t count;
    void* variables[];
};

// libogc's main thread runs on a stack of 128 KB that default_stacks.o defines, and this points to its top.
// The symbol is weak so that a host can replace the stack; such a host sets _nativeaot_main_stack_size too.
extern "C" void* __ppc_main_sp;
extern "C" __attribute__((weak)) uint32_t _nativeaot_main_stack_size;
static const size_t DefaultMainStackSize = 128 * 1024;
// libogc's default for a thread created without a stack size.
static const size_t DefaultThreadStackSize = 64 * 1024;

// crt0 and KThreadPrepare push an 8 byte frame at the 8 byte aligned top of each stack, with a back chain of all
// ones. Its second word is where the thread's first function saves its return address: KThreadExit for the
// threads libogc creates, exit for the main thread. The back chain of every frame below leads to it.
static uintptr_t* FindInitialFrame()
{
    uintptr_t* frame = (uintptr_t*)__builtin_frame_address(0);
    for (int depth = 0; depth < 4096; depth++)
    {
        uintptr_t next = frame[0];
        if (next == UINTPTR_MAX)
        {
            return frame;
        }
        if (next <= (uintptr_t)frame)
        {
            return nullptr;
        }
        frame = (uintptr_t*)next;
    }
    return nullptr;
}

bool PalEmbeddedGetStackBounds(void** stackLow, void** stackHigh)
{
    uintptr_t* initialFrame = FindInitialFrame();
    uintptr_t top = initialFrame != nullptr
        ? (uintptr_t)initialFrame + 2 * sizeof(uintptr_t)
        : ALIGN_UP((uintptr_t)__builtin_frame_address(0), 1024);
    KThread* self = KThreadGetSelf();
    EmuTlsBlock* block = (EmuTlsBlock*)self->user;
    size_t size = DefaultThreadStackSize;
    if (block != nullptr && block->stackSize != 0)
    {
        // A thread that the runtime created: pthread_create put its stack of the size it asked for in the block
        // with the thread's control block, ending at the initial frame.
        size = block->stackSize;
    }
    else if (top == (uintptr_t)__ppc_main_sp)
    {
        size = &_nativeaot_main_stack_size != nullptr ? _nativeaot_main_stack_size : DefaultMainStackSize;
    }
    else
    {
        // The main thread and the threads of the host. A thread that the host created without a stack
        // (pthread_create, LWP_CreateThread) has it in the block that libogc allocates for the thread, right after
        // the thread's control block. A thread with a stack of its own keeps the default size. Both make the control
        // block with malloc; the threads that libogc starts on a static one (KThreadPrepare) do not run managed
        // code.
        uintptr_t stackBase = ALIGN_UP((uintptr_t)(self + 1), 8);
        uintptr_t blockEnd = (uintptr_t)self + malloc_usable_size(self);
        if (stackBase < top && top <= blockEnd && blockEnd - top < 16)
        {
            size = top - stackBase;
        }
    }
    *stackHigh = (void*)top;
    *stackLow = (void*)(top - size);
    return true;
}

static uintptr_t s_emuTlsCount;

// TODO-LLVM: detaches threads from a start trampoline because the C library never runs thread-local destructors; remove
//   once the PAL has a thread-exit notification that does not need them. See issue #429.
// libogc runs no thread-exit hooks. The threads that the runtime creates run PalEmbeddedThreadExit when their start
// routine returns. For any other thread, a thread of the host, the first use of thread-locals returns from the
// thread's first function to WiiThreadExit rather than to KThreadExit: this replaces the return address in the
// initial frame. Such a thread must end by returning from its first function: pthread_exit and KThreadExit skip
// the hook.
static void HookThreadExit();

// Returns the thread-locals of the current thread, with room for at least the given number of variables. The first
// call of a thread that the runtime did not create (stackSize is 0) hooks its exit.
static EmuTlsBlock* GetTlsBlock(uintptr_t index, size_t stackSize = 0)
{
    KThread* self = KThreadGetSelf();
    EmuTlsBlock* block = (EmuTlsBlock*)self->user;
    if (block == nullptr || block->count < index)
    {
        if (block == nullptr && stackSize == 0)
        {
            HookThreadExit();
        }
        uintptr_t oldCount = block != nullptr ? block->count : 0;
        uintptr_t count = __atomic_load_n(&s_emuTlsCount, __ATOMIC_RELAXED) + 16;
        block = (EmuTlsBlock*)realloc(block, sizeof(EmuTlsBlock) + count * sizeof(void*));
        if (block == nullptr)
        {
            abort();
        }
        if (oldCount == 0)
        {
            block->destructors = nullptr;
            block->stackSize = stackSize;
        }
        memset(&block->variables[oldCount], 0, (count - oldCount) * sizeof(void*));
        block->count = count;
        self->user = block;
    }
    return block;
}

void PalEmbeddedThreadStarted(size_t stackSize)
{
    GetTlsBlock(0, stackSize);
}

extern "C" void* __emutls_get_address(EmuTlsObject* object)
{
    uintptr_t index = __atomic_load_n(&object->index, __ATOMIC_ACQUIRE);
    if (index == 0)
    {
        // A number lost to a concurrent first access is not reused.
        uintptr_t fresh = __atomic_add_fetch(&s_emuTlsCount, 1, __ATOMIC_RELAXED);
        index = __atomic_compare_exchange_n(&object->index, &index, fresh, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)
            ? fresh : index;
    }

    EmuTlsBlock* block = GetTlsBlock(index);
    void* variable = block->variables[index - 1];
    if (variable == nullptr)
    {
        variable = memalign(object->align > sizeof(void*) ? object->align : sizeof(void*), object->size);
        if (variable == nullptr)
        {
            abort();
        }
        if (object->initialValue != nullptr)
        {
            memcpy(variable, object->initialValue, object->size);
        }
        else
        {
            memset(variable, 0, object->size);
        }
        block->variables[index - 1] = variable;
    }
    return variable;
}

// Registers a destructor for a thread-local object, to run when the thread exits (the destructors of a thread run
// in the reverse order of their registration).
extern "C" int __cxa_thread_atexit(void (*destructor)(void*), void* object, void* dso)
{
    ThreadDestructor* entry = (ThreadDestructor*)malloc(sizeof(ThreadDestructor));
    if (entry == nullptr)
    {
        return -1;
    }
    EmuTlsBlock* block = GetTlsBlock(0);
    entry->destructor = destructor;
    entry->object = object;
    entry->next = block->destructors;
    block->destructors = entry;
    return 0;
}

// libogc up to 3.2.1 leaves an exiting thread the owner of the FPU (SPRG3), so the next thread to use it saves the
// FPU registers into the control block of the finished thread, which pthread_join has freed by then. libogc fixed
// this in its commit 7d4b8b3 ("avoid keeping stale FPU context on thread exit"), which no release has yet: 3.2.1 is
// the latest, and a build of libogc from its repository reports the same version, where this is a harmless repeat.
// TODO-LLVM: Remove this once the libogc that the port supports at least has the fix.
#if _V_MAJOR_ < 3 || (_V_MAJOR_ == 3 && (_V_MINOR_ < 2 || (_V_MINOR_ == 2 && _V_PATCH_ <= 1)))
static void ReleaseFpu()
{
    PPCIrqState state = PPCIrqLockByMsr();
    if (PPCMfspr(SPRG3) == (u32)KThreadGetSelf())
    {
        PPCMtspr(SPRG3, 0);
    }
    PPCIrqUnlockByMsr(state);
}
#else
static void ReleaseFpu()
{
}
#endif

// Runs the destructors of the thread-locals of the current thread, frees them, and releases the FPU.
void PalEmbeddedThreadExit()
{
    KThread* self = KThreadGetSelf();
    EmuTlsBlock* block = (EmuTlsBlock*)self->user;
    if (block != nullptr)
    {
        // A destructor can register another one.
        while (block->destructors != nullptr)
        {
            ThreadDestructor* entry = block->destructors;
            block->destructors = entry->next;
            entry->destructor(entry->object);
            free(entry);
        }
        for (uintptr_t i = 0; i < block->count; i++)
        {
            free(block->variables[i]);
        }
        free(block);
        self->user = nullptr;
    }

    ReleaseFpu();
}

// The return address of the first function of a thread of the host that uses thread-locals.
extern "C" NOINLINE __attribute__((noreturn)) void WiiThreadExit(sptr result)
{
    // The detach ends with PalEmbeddedThreadExit.
    PalEmbeddedDetachCurrentThread();
    KThreadExit(result);
    __builtin_unreachable();
}

static void HookThreadExit()
{
    uintptr_t* initialFrame = FindInitialFrame();
    if (initialFrame != nullptr && initialFrame[1] == (uintptr_t)&KThreadExit)
    {
        initialFrame[1] = (uintptr_t)&WiiThreadExit;
    }
}
