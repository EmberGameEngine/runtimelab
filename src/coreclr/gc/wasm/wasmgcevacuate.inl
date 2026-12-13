// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// Opportunistic evacuation, after Immix. A full pass that finds much free
// space trapped in partly used blocks picks the sparsest old blocks as
// candidates. When the marker reaches an object in a candidate, it copies the
// object into a hole of another block, leaves the new address in the old
// copy and updates the slot it came from. The candidates end up empty, and
// the sweep keeps or frees them like any other empty block.
//
// The shadow stack is scanned conservatively, so every stack root is pinned.
// Pinned handles and explicitly pinned allocations are pinned too. A scan of
// the pinning roots before the mark cancels each candidate they point into,
// so no object that moved can be pinned later in the same pass. Exact roots,
// heap references and handles are updated when the mark reaches them. The
// handles it does not trace (weak and dependent ones, weak interior
// pointers) and the finalization queue are updated once the mark is done.

namespace
{
struct EvacuationEntry
{
    void* block;
    uint32_t live;
    uint32_t usable;
    uint32_t free;
};

int CompareLive(const void* a, const void* b)
{
    uint32_t x = static_cast<const EvacuationEntry*>(a)->live;
    uint32_t y = static_cast<const EvacuationEntry*>(b)->live;
    return x < y ? -1 : x > y;
}

int CompareFree(const void* a, const void* b)
{
    uint32_t x = static_cast<const EvacuationEntry*>(a)->free;
    uint32_t y = static_cast<const EvacuationEntry*>(b)->free;
    return x < y ? -1 : x > y;
}

// Mirrors the allocation helpers of the runtime: an object of a type with
// RequiresAlign8, or an array of such value types, keeps its address modulo
// 8 when it moves. The flag shares the low half of the flags word with the
// component size, so arrays take it from their element type.
bool NeedsAlign8(uint8_t* p)
{
    // MethodTable::RequiresAlign8Flag, an extended flag.
    constexpr uint32_t RequiresAlign8 = 0x1000;
    MethodTable* type = (MethodTable*)method_table(p);
    if (!type->HasComponentSize())
        return (*(uint32_t*)type & RequiresAlign8) != 0;
    if (!type->IsArray())
        return false;
    MethodTable* element = type->GetRelatedParameterType();
    return element->IsValueType() && !element->HasComponentSize() && (*(uint32_t*)element & RequiresAlign8) != 0;
}
}

bool WasmGCHeap::StartEvacuation(ScanContext* sc)
{
    if (m_condemned != max_generation || m_noGc || !m_evacuateMode)
        return false;
    bool requested = m_compactRequested || m_releaseEmpty || m_evacuateMode == 2;

    // The free space of partly used blocks as of their last sweep bounds
    // the space trapped now, since allocation only fills holes. Skip the
    // walk of the holes when even that is too little.
    size_t trapped = 0;
    size_t smallBlocks = 0;
    for (Block* block = m_blocks; block; block = block->next)
    {
        if (block->dedicated)
            continue;
        ++smallBlocks;
        SmallBlock* small = Small(block);
        if (small->liveBytes)
            trapped += Capacity - small->liveBytes;
    }
    constexpr size_t MiB = 1024 * 1024;
    size_t threshold = requested ? 1 : max(MiB, m_committed / 100 * m_evacuatePercent);
    if (trapped < threshold)
        return false;

    auto* entries = (EvacuationEntry*)malloc(smallBlocks * sizeof(EvacuationEntry));
    if (!entries)
        return false;

    // A block is worth evacuating when at most half of it is live, or most
    // of it for an explicit compacting request.
    size_t maxLive = requested ? Capacity - Capacity / 8 : Capacity / 2;
    size_t count = 0;
    size_t usable = 0;
    trapped = 0;
    for (Block* block = m_blocks; block; block = block->next)
    {
        if (block->dedicated)
            continue;
        SmallBlock* small = Small(block);
        // Holes of at least MinRefill take objects of any size. Shorter ones
        // only take small objects, and only some of them fit.
        size_t coarse = 0;
        size_t fine = 0;
        for (unsigned bin = 0; bin < BinCount; ++bin)
        {
            for (uint8_t* hole = small->holes[bin]; hole; hole = NextHole(hole))
                (bin >= Bin(MinRefill) ? coarse : fine) += unused_array_size(hole);
        }
        // The listed holes are free now. A block allocated in since its
        // sweep may hold more than its live bytes then, dead or alive.
        size_t occupied = Capacity - min(Capacity, coarse + fine);
        size_t live = block->youngest != 0 ? min(occupied, (size_t)small->liveBytes) : occupied;
        if (live)
            trapped += Capacity - occupied;
        bool eligible = live && live <= maxLive && !small->holdsPinned;
        EvacuationEntry& entry = entries[count++];
        entry.block = small;
        entry.live = eligible ? (uint32_t)live : UINT32_MAX;
        entry.usable = (uint32_t)(coarse + fine / 2);
        entry.free = (uint32_t)(coarse + fine);
        usable += entry.usable;
    }

    if (trapped < threshold)
    {
        free(entries);
        return false;
    }

    // Admit the sparsest candidates while their live data fits into three
    // quarters of the usable space of the remaining blocks.
    qsort(entries, count, sizeof(EvacuationEntry), CompareLive);
    size_t moving = 0;
    size_t admitted = 0;
    for (size_t i = 0; i < count && entries[i].live != UINT32_MAX; ++i)
    {
        size_t remaining = usable - entries[i].usable;
        if ((moving + entries[i].live) * 4 > remaining * 3)
            break;
        usable = remaining;
        moving += entries[i].live;
        static_cast<SmallBlock*>(entries[i].block)->evacuation = EvacuateActive;
        ++admitted;
    }

    // No object that a pinning root refers to may move.
    if (admitted)
    {
        GCScan::GcScanRoots(KeepPinned, max_generation, max_generation, sc);
        Ref_TracePinningRoots(max_generation, max_generation, sc, KeepPinned);
        admitted = 0;
        for (size_t i = 0; i < count; ++i)
        {
            auto* block = static_cast<SmallBlock*>(entries[i].block);
            if (!block->evacuation)
                continue;
            ++admitted;
            // The old-start map marks the moved objects until the sweep
            // rebuilds it, and the sweep must not keep the old layout.
            memset(block->oldStarts, 0, sizeof(block->oldStarts));
            block->denseCount = 0;
        }
    }

    // Fill the fullest blocks first, so empty blocks are used last.
    m_targets = admitted ? (SmallBlock**)malloc(count * sizeof(SmallBlock*)) : nullptr;
    if (!m_targets)
    {
        for (size_t i = 0; i < count; ++i)
            static_cast<SmallBlock*>(entries[i].block)->evacuation = 0;
        free(entries);
        return false;
    }
    qsort(entries, count, sizeof(EvacuationEntry), CompareFree);
    m_targetCount = 0;
    for (size_t i = 0; i < count; ++i)
    {
        auto* block = static_cast<SmallBlock*>(entries[i].block);
        if (!block->evacuation && entries[i].free)
            m_targets[m_targetCount++] = block;
    }
    free(entries);

    m_fine = {};
    m_fine.lowBin = 0;
    m_fine.highBin = Bin(MinRefill) - 1;
    m_fine.bin = m_fine.highBin + 1;
    m_coarse = {};
    m_coarse.lowBin = Bin(MinRefill);
    m_coarse.highBin = BinCount - 1;
    m_coarse.bin = m_coarse.highBin + 1;
    m_movedBytes = 0;
    m_movedObjects = 0;
    return true;
}

void WasmGCHeap::KeepPinned(Object** slot, ScanContext*, uint32_t flags)
{
    if (!(flags & GC_CALL_PINNED) || !*slot)
        return;
    auto* heap = static_cast<WasmGCHeap*>(g_theGCHeap);
    auto* p = (uint8_t*)*slot;
    if (flags & GC_CALL_INTERIOR)
        p = (uint8_t*)heap->GetContainingObject(p, true);
    Block* block = p ? heap->Find(p) : nullptr;
    if (block && Evacuating(block))
        Small(block)->evacuation = 0;
}

// Steps to the next listed hole of the cursor's bins, in the order of the
// target blocks. Each hole's link is read before anything is copied into it.
bool WasmGCHeap::NextTarget(EvacuationCursor& cursor)
{
    for (;;)
    {
        if (cursor.hole)
        {
            uint8_t* hole = cursor.hole;
            cursor.hole = NextHole(hole);
            cursor.ptr = hole;
            cursor.end = hole + unused_array_size(hole);
            cursor.owner = m_targets[cursor.block];
            // The copies change the layout: no dense shortcut in the sweep,
            // and a fresh object-start index.
            cursor.owner->denseCount = 0;
            cursor.owner->indexed = 0;
            return true;
        }
        if (cursor.block >= m_targetCount)
        {
            cursor.ptr = cursor.end = nullptr;
            return false;
        }
        if (cursor.bin > cursor.lowBin)
            cursor.hole = m_targets[cursor.block]->holes[--cursor.bin];
        else
        {
            ++cursor.block;
            cursor.bin = cursor.highBin + 1;
        }
    }
}

// Carves room for an object from the cursor's current hole. The rest of the
// hole stays a free object, so the block remains walkable during the pass.
uint8_t* WasmGCHeap::EvacuationSpace(EvacuationCursor& cursor, size_t bytes, int parity, SmallBlock*& owner)
{
    bool fine = &cursor == &m_fine;
    for (unsigned attempt = 0;; ++attempt)
    {
        if (cursor.ptr)
        {
            size_t pad = parity >= 0 && ((size_t)cursor.ptr & 7) != (size_t)parity ? MinObject : 0;
            size_t needed = bytes + pad;
            size_t room = cursor.end - cursor.ptr;
            if (room == needed || room >= needed + MinObject)
            {
                uint8_t* object = cursor.ptr;
                if (pad)
                {
                    header(object)->SetFree(MinObject);
                    object += MinObject;
                }
                cursor.ptr = object + bytes;
                if (cursor.ptr == cursor.end)
                    cursor.ptr = cursor.end = nullptr;
                else
                    header(cursor.ptr)->SetFree(cursor.end - cursor.ptr);
                owner = cursor.owner;
                return object;
            }
            // Keep a roomy rest for the next objects rather than give it up
            // for one that does not fit.
            if (attempt >= 8 || (!fine && room >= MinRefill))
                return nullptr;
        }
        if (!NextTarget(cursor))
            return nullptr;
    }
}

uint8_t* WasmGCHeap::Evacuate(uint8_t* p, Work& next, Block* block)
{
    SmallBlock* small = Small(block);
    size_t index = block->Index(p);
    if (Moved(small, index))
        return Forwardee(p);
    if (small->evacuation == EvacuateActive && !small->live.Test(index))
    {
        constexpr size_t FineObject = 512;
        size_t bytes = ObjectSize(p);
        int parity = NeedsAlign8(p) ? (int)((size_t)p & 7) : -1;
        SmallBlock* owner = nullptr;
        uint8_t* copy = bytes <= FineObject ? EvacuationSpace(m_fine, bytes, parity, owner) : nullptr;
        if (!copy)
            copy = EvacuationSpace(m_coarse, bytes, parity, owner);
        if (copy)
        {
            // The sync word moves too, with the hash code and the
            // finalizer-run bit. A moved object was never pinned.
            unsigned age = Age(block, p);
            memcpy(copy - plug_skew, p - plug_skew, bytes);
            Forwardee(p) = copy;
            small->oldStarts[index / 32] |= 1u << (index % 32);
            // Free space has no age bits, so the copy's age can be or'ed in.
            owner->age.Set(copy - owner->first, age);
            owner->youngest = (uint8_t)min((unsigned)owner->youngest, age);
            owner->oldest = (uint8_t)max((unsigned)owner->oldest, age);
            m_movedBytes += bytes;
            ++m_movedObjects;
            TraceInBlock(copy, false, next, owner);
            return copy;
        }
    }
    TraceInBlock(p, false, next, block);
    return p;
}

inline void WasmGCHeap::TraceSlot(uint8_t** slot, Work& next, Block* hint)
{
    uint8_t* target = *slot;
    if (!target)
        return;
    Block* block = hint && hint->Contains(target) ? hint : Find(target);
    if (!block)
        return;
    if (Evacuating(block))
    {
        uint8_t* moved = Evacuate(target, next, block);
        if (moved != target)
            *slot = moved;
    }
    else
        TraceInBlock(target, false, next, block);
}

void WasmGCHeap::MarkSlot(Object** slot, uint32_t flags)
{
    auto* value = (uint8_t*)*slot;
    auto* object = (flags & GC_CALL_INTERIOR) ? (uint8_t*)GetContainingObject(value, true) : value;
    Block* block = object ? Find(object) : nullptr;
    if (!block)
        return;
    Work next = {};
    if (!Evacuating(block))
        TraceInBlock(object, (flags & GC_CALL_PINNED) != 0, next, block);
    else if (flags & GC_CALL_PINNED)
    {
        // The scan before the mark cancels every block a pinning root
        // refers to, so this only happens if the roots changed since.
        SmallBlock* small = Small(block);
        if (Moved(small, block->Index(object)))
            HeapCorrupt("pinned root to an evacuated object", value);
        small->evacuation = EvacuateCancelled;
        TraceInBlock(object, true, next, block);
    }
    else
    {
        uint8_t* moved = Evacuate(object, next, block);
        if (moved != object)
            *slot = (Object*)(value + (moved - object));
    }
    DrainEvacuating(next);
}

// Mark's loop with slot updates. It traces reference runs slot by slot.
void WasmGCHeap::DrainEvacuating(Work next)
{
    while (next.object || m_pending)
    {
        uint8_t* p = next.object;
        Block* block = next.owner;
        next.object = nullptr;
        if (!p)
        {
            block = m_pending;
            p = block->dedicated ? block->first : block->At(Small(block)->live.Pop());
            if (block->dedicated || !Small(block)->live.groups)
                m_pending = block->pendingNext;
        }
        go_through_object_nostart(method_table(p), p, size(p), slot, { TraceSlot(slot, next, block); });
    }
}

uint8_t* WasmGCHeap::NewAddress(uint8_t* value, bool interior)
{
    Block* block = Find(value);
    if (!block || !Evacuating(block))
        return value;
    uint8_t* object = interior ? Locate(block, value) : value;
    return Moved(Small(block), block->Index(object)) ? value + (Forwardee(object) - object) : value;
}

void WasmGCHeap::Relocate(Object** slot, ScanContext*, uint32_t flags)
{
    if (*slot)
    {
        auto* heap = static_cast<WasmGCHeap*>(g_theGCHeap);
        *slot = (Object*)heap->NewAddress((uint8_t*)*slot, (flags & GC_CALL_INTERIOR) != 0);
    }
}

void WasmGCHeap::FinishEvacuation(ScanContext* sc)
{
    // The handles that the mark does not trace, including the primaries of
    // dependent handles and weak interior pointers.
    sc->promotion = false;
    GCScan::GcScanHandles(Relocate, max_generation, max_generation, sc);
    sc->promotion = true;
    // Queue entries of finalizable objects that are still reachable.
    CFinalize& queue = m_finalize;
    for (unsigned seg = 0; seg < (unsigned)CFinalize::FreeListSeg; ++seg)
    {
        for (Object** i = queue.SegQueue(seg); i < queue.SegQueueLimit(seg); ++i)
            *i = (Object*)NewAddress((uint8_t*)*i, false);
    }

    m_evacuating = false;
    for (Block* block = m_blocks; block; block = block->next)
    {
        if (!block->dedicated)
            Small(block)->evacuation = 0;
    }
    free(m_targets);
    m_targets = nullptr;
    m_targetCount = 0;
    Current().compacted = m_movedObjects != 0;
}
