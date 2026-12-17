# Building the NativeAOT-LLVM runtime for the Wii and the GameCube

The Wii and the GameCube have one PowerPC 750 core (Broadway, Gekko), big-endian, with a double-precision FPU. The Wii gives an application 24 MB of MEM1 and about 54 MB of MEM2, the GameCube 24 MB. ILC compiles the managed code as it would for big-endian ARM. clang then compiles the bitcode for the PowerPC EABI, and devkitPPC links it with libogc into a DOL. Both consoles use one SDK: the same runtime links with libogc's Wii libraries (`-mrvl`) or its GameCube ones (`-mogc`).

The runtime is the one of the [PSP](nativeaot-llvm-psp.md) and [Horizon](nativeaot-llvm-horizon.md): the workstation GC without concurrent collections, the portable helpers and emulated exception handling, on the console OS layer (`src/coreclr/gc/console`, the console parts of `PalUnix.cpp` and `src/native/libs/System.Native/console`), here over libogc's threads. The managed libraries are the linux-arm ones, with CoreLib and the private libraries built big-endian.

## Big-endian ARM code on PowerPC

`--targetarch:armeb` is ARM with big-endian data: the type system, the layouts, the calling convention and every ARM switch in ILC stay as they are, and only the byte order changes. ILC emits its data in target order, gives the RVA data of `InitializeArray` and `CreateSpan` a byte-swapped copy per element size, and passes the JIT `JitBigEndian=1`, which guards the folds and transforms that assume little-endian memory. NativeFormat streams stay little-endian; the managed readers swap under `BIGENDIAN`. The LLVM target is `armebv7-unknown-linux-gnueabihf`.

The bitcode has no ARM intrinsics, and its data layout matches the PowerPC EABI for every type the JIT uses (64-bit integers and doubles are 8-aligned on both), so clang compiles it for PowerPC as it is. The runtime is built with the ARM definitions (`HOST_ARM`, `TARGET_ARM`) and `-DBIGENDIAN`, as the PSP runtime is for MIPS.

The calling conventions differ where ILC lowers aggregates for ARM: a structure passed or returned by value in a P/Invoke, an `UnmanagedCallersOnly` method or an unmanaged function pointer call arrives wrong. Scalars and pointers match.

## Prerequisites

- devkitPro with devkitPPC and libogc 3.2.1 or newer. Set `DEVKITPRO` to its installation, as devkitPro's installer does.
- clang and the LLVM tools, as for [Horizon](nativeaot-llvm-horizon.md#prerequisites). The script takes them from `LLVM_BIN`, or else from the `PATH`.
- cmake and ninja.

## Build the SDK

The JIT and ILC must come from the same tree, since big-endian support changed the JIT-EE interface (`getArrayInitializationData` takes the element size). To build them and the SDK, run the following from the repository root.

```bash
# The LLVM JIT and jitinterface (configure once with eng/native/gen-buildsys.sh and -DCLR_CMAKE_BUILD_LLVM_JIT=1)
ninja -C artifacts/obj/coreclr/osx.arm64.Release clrjit_universal_llvm32_arm64 jitinterface_arm64
# ILC, after copying the two libraries to artifacts/bin/coreclr/osx.arm64.Release/
./dotnet.sh build src/coreclr/tools/aot/ILCompiler/ILCompiler.csproj -c Release
./eng/consoles/build-console-sdk.sh wii
```

The script builds the runtime into `artifacts/obj/coreclr/wii.arm.Release` and installs it. It then copies the managed libraries next to it, and stops if they are missing or were built with other runtime offsets. On a clean checkout, build CoreLib and the private libraries big-endian with the offsets of the Wii runtime, the framework and the browser System.Security.Cryptography (see below), then run the script again:

```bash
mkdir -p artifacts/obj/coreclr/linux.arm.Release/nativeaot/Runtime/Llvm
cp artifacts/obj/coreclr/wii.arm.Release/nativeaot/Runtime/Llvm/AsmOffsets.cs artifacts/obj/coreclr/linux.arm.Release/nativeaot/Runtime/Llvm/
./build.sh clr.nativeaotlibs -a arm -os linux -c Release /p:NativeAotLlvm=true /p:IsBigEndian=true
./build.sh libs.sfx -a arm -os linux -c Release /p:NativeAotLlvm=true
./dotnet.sh build src/libraries/System.Security.Cryptography/src/System.Security.Cryptography.csproj -c Release \
  -f net11.0-browser -p:TargetOS=browser -p:TargetArchitecture=wasm -p:RuntimeFlavor=CoreCLR
./eng/consoles/build-console-sdk.sh wii
```

The big-endian build changes only CoreLib and the private libraries, so `FRAMEWORK_ARTIFACTS` can point at the `artifacts` directory of a checkout that built the linux-arm framework instead of `libs.sfx`. The big-endian libraries take the place of the little-endian ones in `artifacts/bin/coreclr/linux.arm.Release`, so build the SDKs of the other consoles from another checkout or point their `MANAGED_ARTIFACTS` at one. `MANAGED_ARTIFACTS` and `JOBS` work as for Horizon.

All console SDKs take System.Security.Cryptography from the browser build: its hashes are managed, and `RandomNumberGenerator` goes through `SystemNative_GetCryptographicallySecureRandomBytes`, where the Unix build would load OpenSSL at run time. That keeps libraries that reference it on rare paths (System.Text.Json seeds its own Marvin hash with it) linkable.

## SDK layout

Everything is in `artifacts/bin/coreclr/wii.arm.Release/aotsdk`.

| Path | Contents |
| --- | --- |
| `libRuntime.Llvm.a` | The runtime and the workstation GC. |
| `libEmulatedExceptionHandling.a` | Exception dispatch for `LlvmExceptionHandlingModel=emulated`. |
| `libstandalonegc-disabled.Llvm.a` | Turns off loading a standalone GC. |
| `libSystem.Native.a` | The part of System.Native that the managed libraries need on the consoles. |
| `libaotminipal.a` | Platform helpers used by the runtime and System.Native. |
| `libstdc++compat.a` | The nothrow `new` and `delete` that the runtime calls. devkitPPC's gcc links no C++ library. |
| `libbootstrapperdll.Llvm.o` | Startup code for a library that the host calls into. |
| `llvm/` | System.Private.CoreLib and the other private managed libraries, big-endian. |
| `framework/` | The framework assemblies. |

## Compile and link an application

Pass ILC the arguments of [Horizon](nativeaot-llvm-horizon.md#compile-and-link-an-application) with the big-endian target: `--targetarch:armeb`, `--codegenopt:Target=armebv7-unknown-linux-gnueabihf` and `--codegenopt:LlvmExceptionHandlingModel=emulated`. Compile each bitcode module that ILC writes for the 750:

```bash
clang --target=powerpc-unknown-eabi -mcpu=750 -mhard-float -femulated-tls -Xclang -fno-use-init-array \
  -O2 -ffunction-sections -fdata-sections -Wno-override-module -c module.bc -o module.o
```

Thread-locals are emulated: r2 is the EABI small data base and libogc sets up no TLS block. libgcc's `__emutls_get_address` needs pthread keys, which libogc does not have, so the runtime provides its own over `KThread::user`. libogc's linker script keeps only `.ctors`, and `--gc-sections` drops `.init_array`; clang's driver ignores a plain `-fno-use-init-array` for this triple, so it goes through `-Xclang`, for the runtime and for the bitcode.

Link with devkitPPC's gcc and libogc (`-mrvl` and `lib/wii` for the Wii, `-mogc` and `lib/cube` for the GameCube), then make the DOL:

```bash
powerpc-eabi-gcc -mrvl -mcpu=750 -meabi -mhard-float -Wl,--gc-sections -o app.elf host.o *.o \
  $SDK/libbootstrapperdll.Llvm.o $SDK/libRuntime.Llvm.a $SDK/libEmulatedExceptionHandling.a \
  $SDK/libstandalonegc-disabled.Llvm.a $SDK/libSystem.Native.a $SDK/libaotminipal.a $SDK/libstdc++compat.a \
  -L$DEVKITPRO/libogc/lib/wii -logc -lm
elf2dol app.elf app.dol
```

## Host requirements

The host is a regular libogc application that calls the managed exports.

- Tell the runtime the size of the main stack. libogc does not expose it, so the runtime assumes 128 KB unless the host defines `_nativeaot_main_stack_size` (a `u32`). A host that moves the main thread to its own stack with `__ppc_main_sp` must define it.
- Size the memory window. The runtime takes `_nativeaot_memory_size` bytes (16 MB by default; define it as a `u32` to change it) for the GC heap, the shadow stacks and its native data. By default the block comes from newlib's heap, which moves on to MEM2 for good once MEM1 cannot take a request, so the rest of MEM1 goes unused. A host can place it instead by defining `void* _nativeaot_memory_reserve(size_t size, size_t alignment)`, for example off the top of an arena with `SYS_SetArena2Hi`, where newlib's heap does not reach.
- Create threads that run managed code with `pthread_create` or `LWP_CreateThread` and no stack of their own. The runtime then finds their stack in the block libogc allocates with the thread; for any other thread it assumes 64 KB.
- A thread that has run managed code may return from its function: the runtime detaches it and frees its thread-locals on the way out. A thread that ends with `pthread_exit` or `KThreadExit` stays attached.
- libogc 3.2.1 leaves a thread that exits the owner of the FPU, so the next thread to use the FPU saves its registers into the freed control block. The runtime clears the owner for the threads it detaches; a host should do the same for its own threads (with interrupts off, clear SPRG3 if it is the current thread) until devkitPro's libogc has the upstream fix (7d4b8b3).
- The runtime defines the 64-bit `__atomic_*_8` functions weakly, with interrupts masked: Broadway has no 64-bit load-reserve and devkitPPC ships no libatomic. A host may define its own.

## Memory

The runtime manages its window like the PSP's: reserving and committing mark pages in a bitmap, and the whole block is memory taken from startup. The GC starts with a 2 MB segment for small objects and 1 MB segments for large and pinned ones, 4 MB in all, and grows by 2 MB segments. The main thread's shadow stack, as large as the main stack, also comes from the window. A window of 4 MB or less fails at startup (`GC heap initialization failed`). A small application runs in 5 MB; an engine with a 1 MB main stack and its game scripts needs about 5.5 MB.

## Threads

The 750 has one core. The process-wide memory barrier orders the accesses of the current thread (`sync`), and the PAL's atomics mask interrupts. libogc runs no thread-exit hooks and no TLS destructors, so the runtime replaces the return address in the initial frame of each thread it attaches with its own exit path.

## Limitations

- There is no cryptographic random source: libogc has none, and devkitPPC's newlib `getentropy` needs a `_getentropy_r` that libogc does not provide. `RandomNumberGenerator` and `Guid.NewGuid` throw `CryptographicException`.
- P/Invokes and unmanaged entry points must not take or return structures by value: ILC lowers them for ARM. Pass pointers to them instead.
- There are no signals. A hardware fault ends the process. Dolphin with the MMU off reads low addresses without faulting, so a null dereference in native code can pass silently.
- `Exception.StackTrace` is null, as on every NativeAOT-LLVM console.
- On big-endian targets the JIT does not fold `CreateSpan` data (it loads the swapped copy at run time), does not unroll string and span comparisons, and keeps a wide load before a narrowing cast. SIMD constants are still in host order; the 750 has no SIMD the JIT uses.
- There is no EventPipe and no crash dump.
- The port has run in Dolphin, not yet on hardware.

## Run in Dolphin

Dolphin runs a DOL directly, as a Wii or GameCube program. Its log shows `OSReport` text. A GameCube DOL has no region, so Dolphin uses its fallback region, PAL unless `FallbackRegion = 1` is set.
