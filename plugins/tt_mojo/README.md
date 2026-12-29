# TT Mojo plugin

Mojo on tenstorrent hardware

## Run the end-to-end tests on TT-Sim

From the repository root, point `sim` at a directory with the Metalium SDK
under `sdk/usr` and `libttsim_bh.so` and `soc_descriptor.yaml` under `sim/`.

```bash
sim=<path-to-sim>
metal="$sim/sdk/usr/libexec/tt-metalium"
CC=clang CXX=clang++ cmake -G Ninja -S plugins/tt_mojo/shim \
  -B "$sim/build" -DCMAKE_PREFIX_PATH="$sim/sdk/usr"
cmake --build "$sim/build"

./bazelw test --config=tt_mojo --strategy=TestRunner=local \
  --nocache_test_results --test_output=all --local_test_jobs=1 \
  --test_env=MODULAR_TT_SHIM="$sim/build/libmojo_tt_shim.so" \
  --test_env=TT_METAL_SIMULATOR="$sim/sim/libttsim_bh.so" \
  --test_env=TT_METAL_SLOW_DISPATCH_MODE=1 \
  --test_env=TT_METAL_DISABLE_SFPLOADMACRO=1 \
  --test_env=TT_METAL_HOME="$metal" --test_env=TT_METAL_RUNTIME_ROOT="$metal" \
  --test_env=TT_METAL_CACHE="$sim/.tt-cache" \
  //plugins/tt_mojo/max/test:fused_e2e_test.mojo.test \
  //plugins/tt_mojo/max/test:relu_e2e_test.mojo.test \
  //plugins/tt_mojo/max/test:matmul_e2e_test.mojo.test \
  //plugins/tt_mojo/max/test:vector_addition_e2e_test.mojo.test
```

## From Mojo to a single Tensix core

1. `Mojo/lib/Compiler/TTLowering.h` uses LLVM dominance, LoopInfo and
   ScalarEvolution to check the index range and memory accesses. A matrix
   product requires a zero-seeded sum of products over a contiguous row
   and a strided column of one 32x32 tile.
2. `Dataflow.h` visits LLVM instructions starting at the store, tracks
   live tile registers and calls `TTKernelBuilder.h` in dependency order.
   The fused test computes `ReLU(x * y + x)` in one compute kernel. The
   multiply must keep `x` available for the add. Reader and writer kernels
   use the original buffer argument positions.
   The compiler embeds all three sources in the in-memory object along with
   the entry point, output argument index and count width.
3. The driver loads the shim from `MODULAR_TT_SHIM`. Metalium opens device 0
   using the simulator selected by `TT_METAL_SIMULATOR`.
4. `execute_raw_grid_block` reaches `M_driver_queue_execute`. The driver
   checks the grid coverage, resolves the buffers and calls `tt_launch`.
   The shim passes all three sources to `CreateKernelFromString` on logical
   core (0, 0). `SetRuntimeArgs` supplies addresses and tile counts.
   `EnqueueMeshWorkload` executes the program on that core.
5. For matmul, the shim tilizes scratch copies of the inputs and converts
   the result back to row-major order. The generated compute kernel uses
   `matmul_tiles` with FP32 accumulation. Input precision is limited by the
   matrix engine. The test uses small integer-valued Float32 inputs so all
   1,024 results can be checked exactly against a CPU reference.

## Test artifacts

Each local E2E test writes the three sources from its compiled bundle and
the raw Float32 simulator readback under `plugins/tt_mojo/build/`:

| Directory | Kernel sources | Readback |
| --- | --- | --- |
| `relu/` | `reader.cpp`, `compute.cpp`, `writer.cpp` | `relu.f32` |
| `vector_add/` | `reader.cpp`, `compute.cpp`, `writer.cpp` | `vector_add.f32` |
| `fused/` | `reader.cpp`, `compute.cpp`, `writer.cpp` | `fused.f32` |
| `matmul/` | `reader.cpp`, `compute.cpp`, `writer.cpp` | `matmul.f32` |

Use `--nocache_test_results` to recreate these files even when Bazel reuses
a compiled binary. The tests also retain the readback in Bazel test outputs.

To inspect a compilation, set `TT_MOJO_DUMP_DIR` in the Mojo compiler's
environment. The plugin writes `tt_module.ll`, `reader.cpp`, `compute.cpp`
and `writer.cpp` there. Use a separate directory per compilation as in
`Mojo/test/plugin_enabled.mojo`. The shim never reads the dumps.

The [MAX license notice](NOTICE) covers the C++ sources and headers in this plugin.
