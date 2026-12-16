// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// The GC OS interface for the consoles, Horizon (Nintendo 3DS) and the PS Vita. Replaces gcenv.unix.cpp.

#include <cstdint>
#include <cstddef>
#include <cassert>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>

#include "config.gc.h"
#include "common.h"

#include "gcenv.structs.h"
#include "gcenv.base.h"
#include "gcenv.os.h"
#include "gcenv.ee.h"
#include "gcenv.unix.inl"
#include "gcconfig.h"

#include <minipal/memorybarrierprocesswide.h>
#include <minipal/thread.h>

#if defined(TARGET_HORIZON)
extern "C"
{
#include <3ds/result.h>
#include <3ds/svc.h>
#include <3ds/os.h>
}
#elif defined(TARGET_VITA)
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#endif

#include "consolememory.h"

uint32_t g_pageSizeUnixInl = 0x1000;

static const size_t PageSize = 0x1000;
static const size_t BitsPerWord = 32;

// The consoles cannot reserve address space without backing it, so the memory of the GC (and of the PAL and
// System.Native) is a window where reserving only marks pages as taken. A page is either free, reserved or
// reserved and committed.
//
// On Horizon, the window is the part of the heap area above libctru's heap. Committing maps pages there and
// decommitting gives them back to the system.
//
// The PS Vita cannot map memory at a chosen address, and it backs a memory block when it allocates it. The
// window is one memory block that the runtime allocates at startup, so committing only marks and zeroes
// pages, and decommitting only unmarks them: the system cannot take them back.
#if defined(TARGET_HORIZON)
// libctru allocates its heap at the start of the heap area and sizes it at startup.
extern "C" uint32_t __ctru_heap;
extern "C" uint32_t __ctru_heap_size;

static const size_t MaxWindowPageCount = (OS_HEAP_AREA_END - OS_HEAP_AREA_BEGIN) / PageSize;
#elif defined(TARGET_VITA)
// The size of the window. The host can set it, like newlib's _newlib_heap_size_user.
extern "C" __attribute__((weak)) uint32_t _nativeaot_memory_size;
#if defined(TARGET_VITA)
static const uint32_t DefaultWindowSize = 64 * 1024 * 1024;

static const size_t MaxWindowPageCount = (size_t)512 * 1024 * 1024 / PageSize;
#endif
#endif

static uint32_t s_reservedPages[MaxWindowPageCount / BitsPerWord];
static uint32_t s_committedPages[MaxWindowPageCount / BitsPerWord];
static uintptr_t s_windowBase;
static size_t s_windowPageCount;
static pthread_mutex_t s_windowLock = PTHREAD_MUTEX_INITIALIZER;

static bool IsPageSet(const uint32_t* pages, size_t page)
{
    return (pages[page / BitsPerWord] & (1u << (page % BitsPerWord))) != 0;
}

static void SetPages(uint32_t* pages, size_t first, size_t count, bool value)
{
    for (size_t page = first; page < first + count; page++)
    {
        uint32_t mask = 1u << (page % BitsPerWord);
        if (value)
            pages[page / BitsPerWord] |= mask;
        else
            pages[page / BitsPerWord] &= ~mask;
    }
}

static uintptr_t PageAddress(size_t page)
{
    return s_windowBase + page * PageSize;
}

static uintptr_t WindowEnd()
{
    return PageAddress(s_windowPageCount);
}

// The first page from the given one whose address has the given alignment.
static size_t AlignPage(size_t page, size_t alignment)
{
    return (ALIGN_UP(PageAddress(page), alignment) - s_windowBase) / PageSize;
}

// Finds the first run of pages from *start up to end that are not in the given state.
static bool FindRun(size_t* start, size_t end, bool committed, size_t* runEnd)
{
    while (*start < end && IsPageSet(s_committedPages, *start) == committed)
    {
        (*start)++;
    }

    *runEnd = *start;
    while (*runEnd < end && IsPageSet(s_committedPages, *runEnd) != committed)
    {
        (*runEnd)++;
    }

    return *start < end;
}

static bool MapPages(size_t first, size_t count, bool map)
{
    uint32_t size = (uint32_t)(count * PageSize);
#if defined(TARGET_HORIZON)
    u32 address;
    // Like libctru, free with no permissions: Azahar rejects MEMPERM_DONTCARE.
    Result result = map
        ? svcControlMemory(&address, PageAddress(first), 0, size, MEMOP_ALLOC, MEMPERM_READWRITE)
        : svcControlMemory(&address, PageAddress(first), 0, size, MEMOP_FREE, (MemPerm)0);
    if (R_FAILED(result))
    {
        return false;
    }
#endif

    // The GC needs zeroed memory. Whether Horizon clears the pages it maps is not documented, and on the
    // PS Vita a decommitted page keeps what was written to it, for example by a stack overflow into a guard page.
    if (map)
    {
        memset((void*)PageAddress(first), 0, size);
    }

    return true;
}

// Maps or unmaps the pages of a range that are not yet in the requested state. The bitmap only changes
// at the end, so that a failed commit can find and unmap the runs it mapped.
static bool SetCommitted(size_t first, size_t count, bool commit)
{
    size_t runStart = first;
    size_t runEnd;
    for (; FindRun(&runStart, first + count, commit, &runEnd); runStart = runEnd)
    {
        if (!MapPages(runStart, runEnd - runStart, commit))
        {
            if (commit)
            {
                size_t undoEnd;
                for (size_t undoStart = first; FindRun(&undoStart, runStart, true, &undoEnd); undoStart = undoEnd)
                {
                    MapPages(undoStart, undoEnd - undoStart, false);
                }
            }
            else
            {
                SetPages(s_committedPages, first, runStart - first, false);
            }

            return false;
        }
    }

    SetPages(s_committedPages, first, count, commit);
    return true;
}

// Commits or decommits a reserved range of the window, and releases it if asked.
static bool ChangeRange(void* address, size_t size, bool commit, bool release)
{
    uintptr_t start = (uintptr_t)address;
    if ((start % PageSize) != 0 || start < s_windowBase || start >= WindowEnd() || size > WindowEnd() - start)
    {
        return false;
    }

    size_t first = (start - s_windowBase) / PageSize;
    size_t count = (size + PageSize - 1) / PageSize;

    pthread_mutex_lock(&s_windowLock);

    bool result = true;
    for (size_t page = first; page < first + count && result; page++)
    {
        result = IsPageSet(s_reservedPages, page);
    }

    result = result && SetCommitted(first, count, commit);
    if (result && release)
    {
        SetPages(s_reservedPages, first, count, false);
    }

    pthread_mutex_unlock(&s_windowLock);
    return result;
}

extern "C" void* ConsoleReserveMemory(size_t size, size_t alignment)
{
    if (size == 0 || size > s_windowPageCount * PageSize)
    {
        return nullptr;
    }

    size_t count = (size + PageSize - 1) / PageSize;
    if (alignment < PageSize)
    {
        alignment = PageSize;
    }

    pthread_mutex_lock(&s_windowLock);

    void* result = nullptr;
    size_t first = AlignPage(0, alignment);
    while (first + count <= s_windowPageCount)
    {
        size_t page = first;
        while (page < first + count && !IsPageSet(s_reservedPages, page))
        {
            page++;
        }

        if (page == first + count)
        {
            SetPages(s_reservedPages, first, count, true);
            result = (void*)PageAddress(first);
            break;
        }

        first = AlignPage(page + 1, alignment);
    }

    pthread_mutex_unlock(&s_windowLock);
    return result;
}

extern "C" bool ConsoleReleaseMemory(void* address, size_t size)
{
    return ChangeRange(address, size, false, true);
}

extern "C" bool ConsoleCommitMemory(void* address, size_t size)
{
    return ChangeRange(address, size, true, false);
}

extern "C" bool ConsoleDecommitMemory(void* address, size_t size)
{
    return ChangeRange(address, size, false, false);
}

#if defined(TARGET_HORIZON)
// The process's commit limit and use, which include the image and libctru's heaps.
static void GetCommitValues(uint64_t* limit, uint64_t* used)
{
    *limit = 0;
    *used = 0;

    Handle resourceLimit;
    if (R_FAILED(svcGetResourceLimit(&resourceLimit, CUR_PROCESS_HANDLE)))
    {
        return;
    }

    ResourceLimitType type = RESLIMIT_COMMIT;
    s64 value;
    if (R_SUCCEEDED(svcGetResourceLimitLimitValues(&value, resourceLimit, &type, 1)))
    {
        *limit = (uint64_t)value;
    }
    if (R_SUCCEEDED(svcGetResourceLimitCurrentValues(&value, resourceLimit, &type, 1)))
    {
        *used = (uint64_t)value;
    }
    svcCloseHandle(resourceLimit);
}
#elif defined(TARGET_VITA)
// The memory that the runtime can use is the window, whatever the rest of the system has free.
static void GetCommitValues(uint64_t* limit, uint64_t* used)
{
    size_t committedPages = 0;
    pthread_mutex_lock(&s_windowLock);
    for (size_t word = 0; word < s_windowPageCount / BitsPerWord; word++)
    {
        committedPages += __builtin_popcount(s_committedPages[word]);
    }
    pthread_mutex_unlock(&s_windowLock);

    *limit = (uint64_t)s_windowPageCount * PageSize;
    *used = (uint64_t)committedPages * PageSize;
}
#endif

bool GCToOSInterface::Initialize()
{
#if defined(TARGET_HORIZON)
    s_windowBase = ALIGN_UP(__ctru_heap + __ctru_heap_size, PageSize);
    if (s_windowBase >= OS_HEAP_AREA_END)
    {
        return false;
    }
    s_windowPageCount = (OS_HEAP_AREA_END - s_windowBase) / PageSize;
#elif defined(TARGET_VITA)
    // User memory blocks are whole pages. A whole number of bitmap words keeps GetCommitValues simple.
    size_t size = &_nativeaot_memory_size != nullptr ? _nativeaot_memory_size : DefaultWindowSize;
    size = ALIGN_UP(size, PageSize * BitsPerWord);
    if (size > MaxWindowPageCount * PageSize)
    {
        return false;
    }

#if defined(TARGET_VITA)
    void* base;
    SceUID block = sceKernelAllocMemBlock("NativeAOT", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, (SceSize)size, nullptr);
    if (block < 0 || sceKernelGetMemBlockBase(block, &base) < 0)
    {
        return false;
    }
    s_windowBase = (uintptr_t)base;
#endif
    s_windowPageCount = size / PageSize;
#endif

    return minipal_initialize_memory_barrier_process_wide();
}

void GCToOSInterface::Shutdown()
{
}

uint64_t GCToOSInterface::GetCurrentThreadIdForLogging()
{
    return (uint64_t)minipal_get_current_thread_id();
}

uint32_t GCToOSInterface::GetCurrentProcessId()
{
#if defined(TARGET_HORIZON)
    // newlib's getpid is a stub that fails.
    u32 processId;
    svcGetProcessId(&processId, CUR_PROCESS_HANDLE);
    return processId;
#else
    return getpid();
#endif
}

bool GCToOSInterface::SetCurrentThreadIdealAffinity(uint16_t srcProcNo, uint16_t dstProcNo)
{
    return true;
}

bool GCToOSInterface::GetCurrentThreadIdealProc(uint16_t* procNo)
{
    return false;
}

uint32_t GCToOSInterface::GetCurrentProcessorNumber()
{
#if defined(TARGET_VITA)
    return (uint32_t)sceKernelGetCpuId();
#else
    return 0;
#endif
}

bool GCToOSInterface::CanGetCurrentProcessorNumber()
{
    return true;
}

void GCToOSInterface::DebugBreak()
{
#if defined(TARGET_HORIZON)
    svcBreak(USERBREAK_ASSERT);
#else
    __builtin_trap();
#endif
}

void GCToOSInterface::Sleep(uint32_t sleepMSec)
{
#if defined(TARGET_HORIZON)
    svcSleepThread((s64)sleepMSec * 1000000);
#elif defined(TARGET_VITA)
    sceKernelDelayThread((SceUInt)sleepMSec * 1000);
#endif
}

void GCToOSInterface::YieldThread(uint32_t switchCount)
{
#if defined(TARGET_HORIZON)
    // A zero sleep only yields to threads of the same priority; Horizon does not time-slice.
    svcSleepThread(0);
#else
    // pthread-embedded sleeps for 1 ms, which also lets threads of a lower priority run.
    sched_yield();
#endif
}

void* GCToOSInterface::VirtualReserve(size_t size, size_t alignment, uint32_t flags, uint16_t node)
{
    assert(!(flags & VirtualReserveFlags::WriteWatch) && "WriteWatch not supported on the consoles");
    return ConsoleReserveMemory(size, alignment);
}

bool GCToOSInterface::VirtualRelease(void* address, size_t size)
{
    return ConsoleReleaseMemory(address, size);
}

void* GCToOSInterface::VirtualReserveAndCommitLargePages(size_t size, uint16_t node)
{
    void* address = ConsoleReserveMemory(size, 0);
    if (address != nullptr && !ConsoleCommitMemory(address, size))
    {
        ConsoleReleaseMemory(address, size);
        return nullptr;
    }

    return address;
}

bool GCToOSInterface::VirtualCommit(void* address, size_t size, uint16_t node)
{
    return ConsoleCommitMemory(address, size);
}

bool GCToOSInterface::VirtualDecommit(void* address, size_t size)
{
    return ConsoleDecommitMemory(address, size);
}

bool GCToOSInterface::VirtualReset(void* address, size_t size, bool unlock)
{
    return false;
}

bool GCToOSInterface::SupportsWriteWatch()
{
    return false;
}

void GCToOSInterface::ResetWriteWatch(void* address, size_t size)
{
    assert(!"should never call ResetWriteWatch on the consoles");
}

bool GCToOSInterface::GetWriteWatch(bool resetState, void* address, size_t size, void** pageAddresses, uintptr_t* pageAddressesCount)
{
    assert(!"should never call GetWriteWatch on the consoles");
    return false;
}

size_t GCToOSInterface::GetCacheSizePerLogicalCpu(bool trueSize)
{
#if defined(TARGET_HORIZON)
    // The ARM11 MPCore of the original 3DS has no L2 cache; this sizes the first
    // generation budget.
    return 256 * 1024;
#else
    // The system does not report its cache sizes. This makes the first generation budget 256 KB.
    return 512 * 1024;
#endif
}

bool GCToOSInterface::SetThreadAffinity(uint16_t procNo)
{
    return false;
}

bool GCToOSInterface::BoostThreadPriority()
{
    return false;
}

const AffinitySet* GCToOSInterface::SetGCThreadsAffinitySet(uintptr_t configAffinityMask, const AffinitySet* configAffinitySet)
{
    return nullptr;
}

size_t GCToOSInterface::GetVirtualMemoryLimit()
{
    return s_windowPageCount * PageSize;
}

size_t GCToOSInterface::GetVirtualMemoryMaxAddress()
{
    return WindowEnd();
}

uint64_t GCToOSInterface::GetPhysicalMemoryLimit(bool* is_restricted)
{
    if (is_restricted != nullptr)
        *is_restricted = false;

    uint64_t limit, used;
    GetCommitValues(&limit, &used);
    return limit;
}

void GCToOSInterface::GetMemoryStatus(uint64_t restricted_limit, uint32_t* memory_load, uint64_t* available_physical, uint64_t* available_page_file)
{
    uint64_t limit, used;
    GetCommitValues(&limit, &used);
    if (restricted_limit != 0)
    {
        limit = restricted_limit;
    }

    uint64_t available = limit > used ? limit - used : 0;

    if (memory_load != nullptr)
        *memory_load = limit != 0 ? (uint32_t)((limit - available) * 100 / limit) : 0;

    if (available_physical != nullptr)
        *available_physical = available;

    if (available_page_file != nullptr)
        *available_page_file = 0;
}

#if defined(TARGET_HORIZON)
// The runtime only runs managed code on core 0 (see PalAttachThread).
static const uint32_t ProcessorCount = 1;
#elif defined(TARGET_VITA)
// The fourth core is the system's.
static const uint32_t ProcessorCount = 3;
#endif

uint32_t GCToOSInterface::GetTotalProcessorCount()
{
    return ProcessorCount;
}

uint32_t GCToOSInterface::GetMaxProcessorCount()
{
    return ProcessorCount;
}

bool GCToOSInterface::CanEnableGCNumaAware()
{
    return false;
}

bool GCToOSInterface::GetNumaInfo(uint16_t* total_nodes, uint32_t* max_procs_per_node)
{
    return false;
}

bool GCToOSInterface::CanEnableGCCPUGroups()
{
    return false;
}

bool GCToOSInterface::GetCPUGroupInfo(uint16_t* total_groups, uint32_t* max_procs_per_group)
{
    return false;
}

bool GCToOSInterface::GetProcessorForHeap(uint16_t heap_number, uint16_t* proc_no, uint16_t* node_no)
{
    if (heap_number == 0)
    {
        *proc_no = 0;
        *node_no = NUMA_NODE_UNDEFINED;
        return true;
    }

    return false;
}

bool GCToOSInterface::ParseGCHeapAffinitizeRangesEntry(const char** config_string, size_t* start_index, size_t* end_index)
{
    return ParseIndexOrRange(config_string, start_index, end_index);
}
