# Frame times with the experimental Wasm collector

This headless simulation moves bouncing actors in fixed steps. Each actor emits a sprite command per frame. One sixteenth of the actors switch targets on each step, keeping another actor's sprite alive for the next 16 frames. This creates a persistent graph with changing references and a stream of short-lived render commands.

Use [NativeAOT-LLVM packages](../../docs/using-nativeaot/github-packages.md) built from a revision that includes `WasmGCFrame`. Publish once, then use the same binary for both runs. These commands are for a shell with the WASI SDK configured.

```sh
dotnet publish -c Release -r wasi-wasm -p:IlcVersion="$VERSION"
app=bin/Release/net11.0/wasi-wasm/publish/WasmGCFrameBench.wasm
wasmtime run -S http --env DOTNET_GCLatencyMode=0 "$app" 2000 6000 1000 500
wasmtime run -S http --env DOTNET_GCLatencyMode=2 "$app" 2000 6000 1000 500
```

Set `VERSION` to the exact package version. Arguments are actor count, measured frames, warmup frames and the frame GC budget in microseconds. The example uses the defaults. Repeat in alternating order and compare checksums at identical actor and frame counts.

* Frame times include simulation, command processing and one call to `WasmGCFrame`. They exclude display, real rendering and sleeps. `p999Us` is the nearest-rank 99.9th percentile. `missed60` counts updates exceeding 1/60 s.
* Slice times cover only calls reporting active or completed work. `overBudget` counts these calls taking longer than the requested budget. Allocation-time collections also affect frame times.
* `gc0`, `gc1` and `gc2` are changes in `GC.CollectionCount` during measurement. Higher generations also count toward lower ones. `committedBytes` and `linearBytes` are the collector's committed bytes and total Wasm linear memory at the last recorded collection. The final explicit collection checks graph integrity after these measurements.

## Results

Five interleaved rounds per configuration with wasmtime 45 on an otherwise idle x64 desktop, using the same binary with `DOTNET_GCLatencyMode=0` (Batch) and `2` (LowLatency). The values are medians in microseconds and MiB. All runs of a configuration produced the same checksum.

| Actors | Budget | Mode | p99 | p99.9 | Mean | Linear memory | Slices over budget | Process CPU |
| ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 2,000 | 500 | Batch | 218 | 359 | 36.1 | 9.31 | | 328 ms |
| 2,000 | 500 | LowLatency | 272 | 361 | 37.1 | 8.56 | 0 of 122 | 297 ms |
| 2,000 | 100 | Batch | 205 | 276 | 34.8 | 9.31 | | 297 ms |
| 2,000 | 100 | LowLatency | 141 | 246 | 38.9 | 8.88 | 81 of 433 | 422 ms |
| 12,000 | 500 | Batch | 2,019 | 3,379 | 334.6 | 23.94 | | 2,438 ms |
| 12,000 | 500 | LowLatency | 853 | 1,227 | 336.0 | 28.94 | 150 of 1,524 | 2,531 ms |

With a small heap, a Batch collection already fits in a frame, so slicing does not lower the tail at a 500 µs budget. With 12,000 actors it more than halves p99 and p99.9 at the same mean frame time, for 5 MiB more linear memory. About one active slice in ten runs over its budget at 12,000 actors, and one in five with a 100 µs budget.

These runs predate the sweep changes that keep the heap from fragmenting. A rerun on top of them, on a busier machine, varied too much to quantify. Its medians kept the same order at 12,000 actors: LowLatency p99 about 30% below Batch, with 3 to 6 MiB more linear memory.
