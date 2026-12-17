# Building the NativeAOT-LLVM runtime for the PSP

The PSP has one Allegrex core (MIPS II with Allegrex extensions and a single-precision FPU) and 24 MB of memory for applications, 52 MB on the later models when `PARAM.SFO` sets `MEMSIZE`. ILC compiles the managed code as it would for linux-arm. clang then compiles the bitcode for o32 MIPS, and pspdev links it with the PSP runtime into an `EBOOT.PBP`.

The runtime is the one of [Horizon](nativeaot-llvm-horizon.md): the workstation GC without concurrent collections, the portable helpers and emulated exception handling, on the console OS layer (`src/coreclr/gc/console`, the console parts of `PalUnix.cpp` and `src/native/libs/System.Native/console`). The managed libraries are the linux-arm ones, built with the LLVM flavor.

## ARM code on MIPS

The managed code depends on the target for its layouts, and ARM and o32 MIPS lay out data the same way: 32-bit little-endian pointers, and 8-byte alignment for 64-bit integers and doubles. The bitcode of ILC has no ARM-specific attributes or intrinsics, so clang compiles it for MIPS as it is. The runtime is built with the ARM definitions (`HOST_ARM`, `TARGET_ARM`), and the few places that emit ARM instructions use their MIPS equivalents on the PSP.

The calling conventions differ where ILC lowers aggregates for ARM. ARM returns a structure of up to 4 bytes in a register, o32 returns every structure in memory, and they pass structures of floats differently. Scalars are lowered by LLVM on both sides and match. Of the runtime functions that managed code calls, only `RhpCreateTypeManager` returns a structure; on the PSP it returns the pointer instead.

LLVM's MIPS backend miscompiles some 64-bit shifts by a variable amount on 32-bit targets. `lowerShiftLeftParts` and `lowerShiftRightParts` build them from 32-bit shifts by the whole, unmasked amount and rely on the hardware to use its low 5 bits, but the optimizer treats those shifts as undefined for amounts of 32 or more. When it can prove the amount is that large, it folds the result to zero. `x << BitOperations.LeadingZeroCount(x)` with a zero upper half is such a case, and it broke the shortest formatting of `float` and `Half` (`1.5f` printed `0. `). C and C++ are affected the same way. The pass plugin `ExpandI64Shifts` expands these shifts into 32-bit operations with masked amounts after the optimizer has run. The o32 sysroot script builds it first and the compiler wrappers of the sysroot load it, so the C libraries and the runtime get it too, and the SDK script copies it into the SDK for the managed code. The sysroot script checks that the wrappers load it: it compiles a source with variable 64-bit shifts and fails if any remain in the IR.

TODO-LLVM: no report of this bug was found in LLVM's issue tracker. Remove the plugin from the wrappers and the SDK once LLVM's MIPS backend masks the amounts itself.

## The o32 sysroot

pspdev compiles its libraries with gcc for Sony's EABI, which clang does not support. The runtime and the application therefore build against an o32 sysroot, `PSP_O32`: pspdev's newlib, pthread-embedded and pspsdk rebuilt by clang for the o32 ABI, with shims at the kernel imports that take more arguments than o32 passes in registers. Everything that runs in user mode, including the application's other code, must come from clang or rustc: pspdev's gcc with `-mabi=32` passes a second leading `float` argument in a different register than LLVM. The sysroot provides:

| Path | Contents |
| --- | --- |
| `bin/psp-o32-clang`, `bin/psp-o32-clang++` | clang with the PSP flags: `--target=mipsel-unknown-elf -mcpu=mips2 -mabi=32 -msingle-float -mfp32 -mno-abicalls -fno-pic -G0 -femulated-tls`. It assembles with pspdev's `psp-as`, which knows the Allegrex and VFPU instructions. |
| `bin/psp-o32-link` | Links with pspdev's `psp-gcc` and the o32 libraries. |
| `bin/psp-prxgen` | pspdev's `psp-prxgen`, fixed to copy `.init_array` into the module. |
| `psp/lib`, `psp/sdk` | The o32 libraries, headers, linker scripts and startup files. 64-bit atomics come from its libatomic, which masks interrupts. |

`eng/consoles/psp/build-o32-sysroot.sh` builds it from the commits of newlib, pthread-embedded and pspsdk that pspdev builds, and the compiler-rt builtins of LLVM. It needs pspdev (`PSPDEV`), clang, git, curl and perl, and builds autoconf and automake if they are not on the `PATH`:

```bash
PSPDEV=/path/to/pspdev ./eng/consoles/psp/build-o32-sysroot.sh /path/to/psp-o32
```

The sources go to `PSP_O32_SRC`, or else to `build/src` in the sysroot. Name steps after the directory to run only those, for example `shims crt`.

## Prerequisites

- pspdev, for its binutils, the libstdc++ headers and the packaging tools. Set `PSPDEV` to its installation.
- The o32 sysroot. Set `PSP_O32` to it.
- clang and the LLVM tools, as for [Horizon](nativeaot-llvm-horizon.md#prerequisites), with the headers and `llvm-config` for the pass plugin. The script takes them from `LLVM_BIN`, or else from the `PATH`.
- cmake and ninja.
- An ILC with the LLVM backend for the build machine.

## Build the SDK

Run the following from the repository root.

```bash
PSPDEV=/path/to/pspdev PSP_O32=/path/to/psp-o32 ./eng/consoles/build-console-sdk.sh psp
```

The script builds the pass plugin into the SDK and the runtime into `artifacts/obj/coreclr/psp.arm.Release`, installs the runtime, and copies the linux-arm managed libraries next to it, as for Horizon. `MANAGED_ARTIFACTS` and `JOBS` work as for Horizon, and System.Security.Cryptography comes from the browser build as there. It stops if `artifacts/obj/coreclr/psp.arm.Release` was configured without the plugin, since CMake keeps the compiler flags of the first configuration; delete that directory then.

The PSP runtime has the same offsets as the Horizon one, so both SDKs take the same managed libraries. Build them as for Horizon, with the offsets of this runtime. Their frozen object heap, which holds the `Type` objects that are created at run time, takes small blocks from the native heap (dotnet/runtime#135956). A frozen object heap that reserves 4 MB at a time does not fit in the memory block of the PSP: `GetType()` throws `OutOfMemoryException` for many types, and so does the formatting of exceptions.

## SDK layout

Everything is in `artifacts/bin/coreclr/psp.arm.Release/aotsdk`.

| Path | Contents |
| --- | --- |
| `ExpandI64Shifts.dylib` (`.so` on Linux) | The pass plugin for clang that the managed code must be compiled with. It runs in the clang of `LLVM_BIN`. |
| `libRuntime.Llvm.a` | The runtime and the workstation GC. |
| `libEmulatedExceptionHandling.a` | Exception dispatch for `LlvmExceptionHandlingModel=emulated`. |
| `libstandalonegc-disabled.Llvm.a` | Turns off loading a standalone GC. |
| `libSystem.Native.a` | The part of System.Native that the managed libraries need on the consoles. |
| `libaotminipal.a` | Platform helpers used by the runtime and System.Native. |
| `libbootstrapperdll.Llvm.o` | Startup code for a library that the host calls into. |
| `llvm/` | System.Private.CoreLib and the other private managed libraries. |
| `framework/` | The framework assemblies. |

## Compile and link an application

Pass ILC the same arguments as for [Horizon](nativeaot-llvm-horizon.md#compile-and-link-an-application), with the ARMv7 target (`--codegenopt:Target=armv7-unknown-linux-gnueabihf`). Compile each bitcode module that ILC writes with the pass plugin of the SDK:

```bash
$PSP_O32/bin/psp-o32-clang -fintegrated-as -O2 -ffunction-sections -fdata-sections -Wno-override-module \
  -fpass-plugin=$SDK/ExpandI64Shifts.dylib -c module.bc -o module.o
```

Managed code needs no Allegrex instructions, and goes through LLVM's assembler: LLVM writes names such as `Array_1<UInt8>` unquoted in the `.ent` directives of MIPS assembly, which `psp-as` rejects.

Link with the sysroot, then make the module and the `EBOOT.PBP` with pspdev's tools and the sysroot's `psp-prxgen`:

```bash
$PSP_O32/bin/psp-o32-link -specs=$PSP_O32/psp/lib/o32-prx.specs -Wl,-q,-T$PSP_O32/psp/sdk/lib/linkfile.prx \
  -Wl,-zmax-page-size=128 -Wl,--gc-sections -o app.elf host.o *.o \
  $SDK/libbootstrapperdll.Llvm.o $SDK/libRuntime.Llvm.a $SDK/libEmulatedExceptionHandling.a \
  $SDK/libstandalonegc-disabled.Llvm.a $SDK/libSystem.Native.a $SDK/libaotminipal.a \
  $PSP_O32/psp/sdk/lib/prxexports.o -lm
psp-fixup-imports app.elf
$PSP_O32/bin/psp-prxgen app.elf app.prx
mksfoex -d MEMSIZE=1 "App" PARAM.SFO
pack-pbp EBOOT.PBP PARAM.SFO NULL NULL NULL NULL NULL app.prx NULL
```

pspdev's `psp-prxgen` copies only `PROGBITS` sections into the module. clang puts static constructors in `.init_array`, so with it they load as zeros, and starting the module jumps to its base address.

Thread locals are emulated: `psp-o32-clang` passes `-femulated-tls`.

## Host requirements

The host is a regular pspsdk application that calls the managed exports.

- Give the main thread a real stack, for example `PSP_MAIN_THREAD_STACK_SIZE_KB(256)`. The runtime gives each thread a shadow stack of the same size as its native stack and checks managed code against both. Threads that run managed code need a real stack too; the default of pthread-embedded is 32 KB.
- Size the memory blocks. newlib's heap (`PSP_HEAP_SIZE_KB`) holds the native objects of the runtime and the `Type` objects created at run time, about 64 KB for a small application. The runtime takes a second block of `_nativeaot_memory_size` bytes (8 MB by default) from the user partition at startup for the GC heap and the shadow stacks. Define it as an `unsigned int` in the host to change it. The runtime also starts a finalizer thread with a 256 KB stack.
- Set `MEMSIZE=1` in `PARAM.SFO` to get the memory of the later models.
- A thread that has run managed code may exit if it is a pthread. pthread-embedded runs the thread-specific destructors when a pthread exits, so the runtime detaches it.

## Memory

The PSP has no MMU, so the runtime manages its block like the window of Horizon, without mapping: reserving and committing mark pages in a bitmap, committing also zeroes them, and the whole block is memory taken from startup. The default GC segments of a 32-bit target (16 MB each for small, large and pinned objects) would not fit, so the PSP GC starts with a 2 MB segment for small objects and 1 MB segments for large and pinned ones, 4 MB in all, and grows by 2 MB segments. `GCSegmentSize` (2 MB or more) still overrides them; large and pinned objects get segments of half its size. A hard limit (`GCHeapHardLimit`) sizes each segment to at least 4 MB, so on the PSP the size of the block is the limit instead.

A small application runs in a 5 MB block. In the default configuration it is about 3 MB of code and data (2.1 MB of managed code, 0.36 MB of runtime), 4 MB of newlib heap, the 8 MB block and two 256 KB stacks, which leaves 8.5 MB of the 24 MB free.

## Threads

The PSP has one core, which sees its own memory accesses in order. Another thread can only observe them after a context switch, so the process-wide memory barrier only orders the accesses of the current thread (`sync`). The scheduler does not share time between threads of the same priority: a thread runs until it blocks or a thread of higher priority wakes. The runtime and the GC yield with `sched_yield`, which sleeps for 1 ms in pthread-embedded, when they wait for another thread.

## Limitations

- There are no signals. A hardware fault ends the process. The compiler checks null references, integer division and stack overflow explicitly.
- The runtime does not map executable data pages, so there are no delegate thunks. Use `UnmanagedCallersOnly` function pointers instead of `Marshal.GetFunctionPointerForDelegate`.
- P/Invokes and unmanaged entry points must not take or return structures by value: ILC lowers them for ARM. Pass pointers to them instead.
- The FPU is single precision. `double` arithmetic runs in software.
- System.Native only has what the core managed libraries need. An API that needs more fails to link.
- There is no EventPipe and no crash dump.
- The port has run in PPSSPP, not yet on hardware.

## Run in PPSSPP

PPSSPP runs an `EBOOT.PBP` directly. Its log shows what the application writes to the standard streams as `[Printf]` lines. Choose the PSP-1000 model to test within 24 MB.
