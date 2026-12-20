# cREXX WebAssembly Runtime & AOT Port (`rxwasm` / `RXWASM-01`)

This port converges cREXX WebAssembly execution onto the **`rxlean`** core
(`UTF8=ON`, `INT64=ON`, 64-bit WASM `i64` `mc_dec64` Base-$10^{18}$ exact decimal)
and **`rxforge`** ahead-of-time compilation for Node, browser Workers and
standalone WASI. Both targets use the same wasm32 object code.

## Built Targets

1. **`rxwasm` (`rxwasm.js` + `rxwasm.wasm` — Engine 4a Dynamic CLI/Node VM)**
   - Built directly from `interpreter/rxvmmain.c` + `librxlean.a` (`MinSizeRel`
     LTO + `emmalloc`, with budgets below 400 KiB raw and 160 KiB gzipped).
   - Executes `.rxbin` closures dynamically (`node rxwasm.js -l <libdir> app.rxbin`),
     supports `__CREXX_VM_*` runtime `GETENV` inquiry, and degrades excluded
     capabilities gracefully with catchable `RXSIGNAL_NOT_IMPLEMENTED` (`12`).
2. **`crexx_ui_vm` (`crexx_ui_vm.mjs` + `crexx_ui_vm.wasm` — Browser UI Worker VM)**
   - Unified onto `librxlean.a` with Asyncify `stdin` suspension (`uiRead`) and
     `stdout`/`stderr` streaming (`uiWrite`) for `web/ui/local-worker.mjs`.
3. **`rxlean_forge_wasm` (`librxlean_forge_wasm.a` — Engine 4b AOT Runtime Archive)**
   - Pairs `rxlean` with the zero-LLVM static `rxvm_forge_package_v1` binder and
     `rxvm_forge_entry_main()` launcher. Forge can link the precompiled
     `librxstdlib_forge_wasm.a` without recompiling the VM.

## Choose the launcher

Both `crexx --forge` and `rxforge` accept `--target=wasi` (or `--target wasi`)
for a standalone `wasi_snapshot_preview1` module with no JavaScript imports.
Choose the source or bytecode command below according to your input.

```sh
crexx --forge --target=wasi app.crexx
rxforge --target wasi app.rxbin
wasmtime app.wasm
```

`--target=wasm32` (alias `wasm`) produces a Node launcher `app.js` and
`app.wasm`. Keep them separate from the standalone output of the same name.
`rxforge --target=wasm32 -o app.mjs` creates an ES module factory for browser
Workers or Node. The older `rxforge --target=wasm32 -o app.wasm` invocation
still selects standalone WASI.

If an imported bytecode package has no autoload hint, name it explicitly.
For example, the Classic `say time()` check uses
`crexx --forge --target=wasi -l library.rxbin -l classlib.rxbin clock.rexx`.
These are bytecode dependencies. Forge selects the native providers from
the loaded modules' metadata.

## Clocks and providers

This port enables `CREXX_VM_CAP_CLOCK` by default. Configure with
`-DCREXX_VM_CAP_CLOCK=OFF` to make clock requests signal catchable
`NOT_IMPLEMENTED` (12). The generic single-threaded port keeps its own
default of OFF. Node and browser Workers use the JavaScript host's local
time. Standalone WASI runtimes sandbox the host's locale and time zone.
Pass a POSIX `TZ` rule explicitly for local time and daylight saving without
a zoneinfo mount, for example `wasmtime --env 'TZ=EST5EDT,M3.2.0/2,M11.1.0/2' app.wasm`.
`XTIME 'U'` always reads UTC. `XTIME 'Z'` reports standard seconds west of UTC.

The port builds `providers/wasm32/rxcstream.a` and `providers/wasm32/rxfs.a`.
Forge links providers on demand. A minimal Level B program needs neither.
For additional providers, Forge searches each `--provider-path` directory
(its `wasm32` subdirectory first), then `CREXX_WASM_PROVIDER_PATH` in the
same order, then `providers/wasm32` beside the runtime archive and in the
SDK's `bin`. Separate directories with semicolons. Host plugins can supply
signature checks, but native object archives cannot satisfy a WebAssembly
link. A missing required provider fails the build before linking. Standalone
provider links use Emscripten's in-memory WasmFS to avoid JavaScript syscall
imports. This does not grant access to the host filesystem.

## Build & Qualify

When the toolchain uses Homebrew’s internal `libexec/emcc`, CMake selects
the matching Homebrew wrapper for linking so it uses the required Python.
Other toolchains use the configured C compiler. To override the launcher,
pass `-DCREXX_WASM_LINK_COMPILER=/path/to/emcc` when configuring the port.

```sh
# 1. Build host SDK (rxas, rxforge, crexx, librxstdlib_forge_wasm.a)
cmake --build cmake-build-release --target rxas rxforge crexx rxc rxc-c fs fs_static cstream rxstdlib_forge_wasm -j8

# 2. Stage the launcher configuration, runtime, providers and dynamic VM
#    in the selected host build. Rebuild to restore missing Forge inputs.
emcmake cmake -S ports/ui-web-wasm -B cmake-build-wasm -G Ninja \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCREXX_WASM_REQUIRE_FORGE=ON \
  -DCREXX_HOST_BUILD_DIR="$PWD/cmake-build-release"
cmake --build cmake-build-wasm -j8

# 3. Run automated Node.js / Worker / pure-WASI CTest qualification
ctest --test-dir cmake-build-wasm --output-on-failure
```

The full check fails if any Forge or driver prerequisite is missing. For a
dynamic VM build or a separate CLOCK=OFF check, leave
`CREXX_WASM_REQUIRE_FORGE` at its default of OFF. Use a separate staging
directory for that build so its archive cannot replace the default runtime.
