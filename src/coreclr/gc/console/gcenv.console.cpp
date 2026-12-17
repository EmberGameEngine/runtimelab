// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// The GC OS interface for the consoles. Replaces gcenv.unix.cpp. The memory window is in consolewindow.cpp, and
// what differs per console is in gc/console/<os> (see consoleplatform.h).

#include <cstdint>
#include <cstddef>
#include <cassert>
#include <cstring>
#include <cstdlib>
#include <pthread.h>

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

#include "consolememory.h"
#include "consoleplatform.h"

uint32_t g_pageSizeUnixInl = 0x1000;

bool GCToOSInterface::Initialize()
{
    if (!ConsoleInitializeWindow())
    {
        return false;
    }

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
    return ConsolePlatformProcessId();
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
    return ConsolePlatformCurrentProcessor();
}

bool GCToOSInterface::CanGetCurrentProcessorNumber()
{
    return true;
}

void GCToOSInterface::DebugBreak()
{
    ConsolePlatformDebugBreak();
}

void GCToOSInterface::Sleep(uint32_t sleepMSec)
{
    ConsolePlatformSleep(sleepMSec);
}

// The GC yields when it waits for a lock or for another thread, which may have a lower priority (the finalizer
// thread, or a game's worker thread that holds a GC lock). Most callers pass a switchCount of 0, so the yield
// cannot escalate, and it must let every lower priority run, see ConsolePlatformYield.
void GCToOSInterface::YieldThread(uint32_t switchCount)
{
    ConsolePlatformYield();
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
    return ConsolePlatformCacheSize();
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
    return ConsoleGetWindowSize();
}

size_t GCToOSInterface::GetVirtualMemoryMaxAddress()
{
    return ConsoleGetWindowEnd();
}

uint64_t GCToOSInterface::GetPhysicalMemoryLimit(bool* is_restricted)
{
    if (is_restricted != nullptr)
        *is_restricted = false;

    uint64_t limit, used;
    ConsolePlatformGetCommitValues(&limit, &used);
    return limit;
}

void GCToOSInterface::GetMemoryStatus(uint64_t restricted_limit, uint32_t* memory_load, uint64_t* available_physical, uint64_t* available_page_file)
{
    uint64_t limit, used;
    ConsolePlatformGetCommitValues(&limit, &used);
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

uint32_t GCToOSInterface::GetTotalProcessorCount()
{
    return ConsolePlatformProcessorCount();
}

uint32_t GCToOSInterface::GetMaxProcessorCount()
{
    return ConsolePlatformProcessorCount();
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
