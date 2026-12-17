# The NativeAOT-LLVM console layer

The consoles (Horizon for the Nintendo 3DS, and the ports that build on it) run the NativeAOT runtime for the LLVM backend on newlib and the SDK of each console. They have no mmap, signals or dynamic linker. This page describes how the runtime is split between the shared console layer and the files of each console, and how to add a console. The page of each console describes how to build its SDK and link an application, for example [Horizon](nativeaot-llvm-horizon.md).

## Layout

A console is any `CLR_CMAKE_TARGET_OS` with a CMake toolchain file in `eng/native/console`. Everything else follows from that name.

| Concern | Shared | Per console (`<os>`) |
| --- | --- | --- |
| CMake | `eng/native/configureconsole.cmake`: sets `CLR_CMAKE_HOST_/TARGET_<OS>`, `CLR_CMAKE_TARGET_CONSOLE` and the `TARGET_<OS>`, `TARGET_CONSOLE` and `BIGENDIAN` definitions | `eng/native/console/<os>.toolchain.cmake`: compiler, sysroot and CPU flags. It may set `NAOT_CONSOLE_SMALL_GC_SEGMENTS`, and define `CONSOLE_COND_CLOCK` in the compile flags |
| SDK script | `eng/consoles/build-console-sdk.sh` | `eng/consoles/<os>/env.sh`: SDK checks, architectures, `CONSOLE_CI_IMAGE`, optional post-install hook |
| GC OS layer | `src/coreclr/gc/console`: `gcenv.console.cpp` (`GCToOSInterface`), `consolewindow.cpp` (the memory window), and the contract in `consoleplatform.h` | `src/coreclr/gc/console/<os>/*.cpp`: the functions of `consoleplatform.h` |
| PAL | `src/coreclr/nativeaot/Runtime/console/PalConsole.cpp`, and hooks in `unix/PalUnix.cpp` | `src/coreclr/nativeaot/Runtime/console/<os>/*.cpp`: `PalConsoleAttachThread` and `PalConsoleGetStackBounds` |
| minipal | `src/native/minipal/console`: `minipalconsole.h`, the single-core `barrier.c`, and the interrupt-masking atomics in `irqatomic.h` | `src/native/minipal/console/<os>/*.c`: the thread id, and a `barrier.c` that replaces the shared one if managed code runs on more than one core |
| System.Native | `src/native/libs/System.Native/console/pal_console.c` | nothing: it uses the platform layer |

The upstream files only have hooks marked with `NAOT-LLVM:` that test `TARGET_CONSOLE` or a feature macro, never the name of a console.

## Contract

`consoleplatform.h` lists what each console implements. A console that misses a function fails to link. In particular:

- **The memory window.** The consoles cannot reserve address space without backing it. The GC, the PAL and System.Native share a window where reserving only marks pages as taken. `ConsolePlatformInitializeWindow` finds the window, or allocates it at startup. `ConsolePlatformMapPages` maps and unmaps pages. A console that cannot map memory at a chosen address allocates the whole window at startup (a flat window), sized with `ConsoleGetFlatWindowSize`. Its `ConsolePlatformMapPages` does nothing, and it reports commit values with `ConsoleGetWindowCommitValues`.
- **Yielding.** The consoles schedule strictly by priority, and a zero sleep or `sched_yield` only lets threads of the same priority run. `ConsolePlatformYield` must let every lower priority run, usually with a 1 ms sleep. The GC and `PalSwitchToThread` yield through it.
- **Threads.** The consoles do not run the destructors of thread locals. System.Native detaches the threads that it creates when they return. A thread that the host creates must not exit after it has run managed code.
- **Condition clock.** The runtime's events and the System.Native monitors take their deadlines on `CONSOLE_COND_CLOCK`, `CLOCK_MONOTONIC` by default. A console whose pthreads always wait on `CLOCK_REALTIME`, such as pthread-embedded, defines it as `CLOCK_REALTIME` in its toolchain file.

## Adding a console

1. Add `eng/native/console/<os>.toolchain.cmake` and `eng/consoles/<os>/env.sh`.
2. Implement `consoleplatform.h` in `src/coreclr/gc/console/<os>/`, the two PAL hooks in `src/coreclr/nativeaot/Runtime/console/<os>/`, and `minipal_console_get_current_thread_id` in `src/native/minipal/console/<os>/`.
3. If the CPU is not ARM, check `src/coreclr/gc/console/consolearch.h`. The runtime keeps the ARM model on every console.
4. Set `CONSOLE_CI_IMAGE` in `env.sh` to a container image with the SDK. The build-only workflow (`.github/workflows/nativeaot-llvm-consoles.yml`) then builds the runtime with `build-console-sdk.sh <os> --runtime-only`.
5. Add a page for the console next to this one.

## Tests

`eng/consoles/run-host-tests.sh` builds and runs, on Linux or macOS, the tests of the parts that do not need a console: the memory window and the thread start and timed waits of System.Native, with fakes for the console. It also runs the tests of the SDK scripts. Nothing in CI runs on a console or an emulator.
