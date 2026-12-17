// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// Tests of the consoles' memory window (src/coreclr/gc/console/consolewindow.cpp), on a fake console whose
// window is a buffer and whose page mapping can be made to fail.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "consolememory.h"
#include "consoleplatform.h"

static int s_failures;

#define CHECK(condition) \
    do { if (!(condition)) { fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); s_failures++; } } while (0)

static const size_t PageSize = 0x1000;
static const size_t WindowPages = 100; // not a whole number of bitmap words

alignas(0x10000) static uint8_t s_window[WindowPages * PageSize];
static bool s_mapped[WindowPages];
static int s_mapCalls;
static int s_failMapCall; // the 1-based map call that fails, or 0

static size_t PageOf(uintptr_t address)
{
    return (address - (uintptr_t)s_window) / PageSize;
}

// The fake console.
extern "C" bool ConsolePlatformInitializeWindow(uintptr_t* base, size_t* pageCount)
{
    *base = (uintptr_t)s_window;
    *pageCount = WindowPages;
    return true;
}

extern "C" bool ConsolePlatformMapPages(uintptr_t address, size_t size, bool map)
{
    s_mapCalls++;
    if (s_failMapCall != 0 && s_mapCalls == s_failMapCall)
    {
        return false;
    }

    for (size_t page = PageOf(address); page < PageOf(address + size); page++)
    {
        // A page is only mapped when it was not, and only unmapped when it was.
        CHECK(s_mapped[page] != map);
        s_mapped[page] = map;
    }
    return true;
}

static uint8_t* Page(size_t page)
{
    return s_window + page * PageSize;
}

static void ReservesAreAlignedAndDisjoint()
{
    uint8_t* first = (uint8_t*)ConsoleReserveMemory(3 * PageSize, 0);
    uint8_t* aligned = (uint8_t*)ConsoleReserveMemory(PageSize, 0x10000);
    uint8_t* second = (uint8_t*)ConsoleReserveMemory(PageSize + 1, 0);

    CHECK(first == Page(0));
    CHECK(aligned == Page(16));
    CHECK(((uintptr_t)aligned % 0x10000) == 0);
    // The pages between the first reserve and the aligned one are still free.
    CHECK(second == Page(3));

    CHECK(ConsoleReleaseMemory(first, 3 * PageSize));
    CHECK(ConsoleReleaseMemory(aligned, PageSize));
    CHECK(ConsoleReleaseMemory(second, 2 * PageSize));

    // Too large or empty.
    CHECK(ConsoleReserveMemory(WindowPages * PageSize + 1, 0) == nullptr);
    CHECK(ConsoleReserveMemory(0, 0) == nullptr);

    // The whole window, then nothing else fits.
    void* all = ConsoleReserveMemory(WindowPages * PageSize, 0);
    CHECK(all == s_window);
    CHECK(ConsoleReserveMemory(PageSize, 0) == nullptr);
    CHECK(ConsoleReleaseMemory(all, WindowPages * PageSize));
}

static void PartialReleaseFreesOnlyThoseRanges()
{
    uint8_t* range = (uint8_t*)ConsoleReserveMemory(8 * PageSize, 0);
    CHECK(range == Page(0));
    CHECK(ConsoleCommitMemory(range, 8 * PageSize));

    // Release the middle two pages: they are unmapped and can be reserved again.
    CHECK(ConsoleReleaseMemory(range + 3 * PageSize, 2 * PageSize));
    CHECK(!s_mapped[3] && !s_mapped[4] && s_mapped[2] && s_mapped[5]);
    CHECK(ConsoleReserveMemory(2 * PageSize, 0) == range + 3 * PageSize);
    CHECK(ConsoleReleaseMemory(range + 3 * PageSize, 2 * PageSize));

    // A range that is not reserved, outside the window or not page aligned cannot change.
    CHECK(!ConsoleReleaseMemory(range + 3 * PageSize, PageSize));
    CHECK(!ConsoleCommitMemory(range + 2 * PageSize, 3 * PageSize));
    CHECK(!ConsoleCommitMemory(range + 1, PageSize));
    CHECK(!ConsoleCommitMemory(s_window + sizeof(s_window), PageSize));
    CHECK(!ConsoleCommitMemory(range, (WindowPages + 1) * PageSize));

    CHECK(ConsoleReleaseMemory(range, 3 * PageSize));
    CHECK(ConsoleReleaseMemory(range + 5 * PageSize, 3 * PageSize));
    for (size_t page = 0; page < WindowPages; page++)
    {
        CHECK(!s_mapped[page]);
    }
}

static void FailedCommitRollsBack()
{
    uint8_t* range = (uint8_t*)ConsoleReserveMemory(10 * PageSize, 0);
    CHECK(range == Page(0));

    // Pages 2-3 and 6 are committed already, so committing 0-9 maps the runs 0-1, 4-5 and 7-9.
    CHECK(ConsoleCommitMemory(range + 2 * PageSize, 2 * PageSize));
    CHECK(ConsoleCommitMemory(range + 6 * PageSize, PageSize));
    memset(range + 2 * PageSize, 0xAB, PageSize);

    // The third run fails: the first two runs are unmapped again, and the pages that were committed before stay
    // committed, with their contents.
    s_mapCalls = 0;
    s_failMapCall = 3;
    CHECK(!ConsoleCommitMemory(range, 10 * PageSize));
    s_failMapCall = 0;
    for (size_t page = 0; page < 10; page++)
    {
        CHECK(s_mapped[page] == (page == 2 || page == 3 || page == 6));
    }
    CHECK(range[2 * PageSize] == 0xAB);

    uint64_t limit, used;
    ConsoleGetWindowCommitValues(&limit, &used);
    CHECK(limit == WindowPages * PageSize);
    CHECK(used == 3 * PageSize);

    // The commit succeeds once the mapping does.
    CHECK(ConsoleCommitMemory(range, 10 * PageSize));
    ConsoleGetWindowCommitValues(&limit, &used);
    CHECK(used == 10 * PageSize);
    CHECK(range[2 * PageSize] == 0xAB);

    CHECK(ConsoleReleaseMemory(range, 10 * PageSize));
    ConsoleGetWindowCommitValues(&limit, &used);
    CHECK(used == 0);
}

static void RecommittedPagesAreZero()
{
    uint8_t* range = (uint8_t*)ConsoleReserveMemory(2 * PageSize, 0);
    CHECK(ConsoleCommitMemory(range, 2 * PageSize));
    memset(range, 0xCD, 2 * PageSize);

    // The fake keeps the bytes of an unmapped page, like a flat window.
    CHECK(ConsoleDecommitMemory(range + PageSize, PageSize));
    CHECK(ConsoleCommitMemory(range, 2 * PageSize));
    CHECK(range[0] == 0xCD);
    for (size_t offset = PageSize; offset < 2 * PageSize; offset++)
    {
        if (range[offset] != 0)
        {
            CHECK(range[offset] == 0);
            break;
        }
    }

    CHECK(ConsoleReleaseMemory(range, 2 * PageSize));
}

static void FlatWindowSizeIsWholeBitmapWords()
{
    // No _nativeaot_memory_size here, so the default, rounded up to 32 pages.
    CHECK(ConsoleGetFlatWindowSize(PageSize) == 32 * PageSize);
    CHECK(ConsoleGetFlatWindowSize(64 * PageSize) == 64 * PageSize);
}

int main()
{
    CHECK(ConsoleInitializeWindow());
    CHECK(ConsoleGetWindowSize() == WindowPages * PageSize);
    CHECK(ConsoleGetWindowEnd() == (uintptr_t)s_window + sizeof(s_window));

    ReservesAreAlignedAndDisjoint();
    PartialReleaseFreesOnlyThoseRanges();
    FailedCommitRollsBack();
    RecommittedPagesAreZero();
    FlatWindowSizeIsWholeBitmapWords();

    if (s_failures != 0)
    {
        fprintf(stderr, "%d checks failed\n", s_failures);
        return 1;
    }
    printf("consolewindow_tests passed\n");
    return 0;
}
