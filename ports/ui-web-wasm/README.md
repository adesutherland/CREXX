# cREXX WebAssembly Runtime & AOT Port (`rxwasm` / `RXWASM-01`)

This port converges cREXX WebAssembly execution onto the **`rxlean`** core
(`UTF8=ON`, `INT64=ON`, 64-bit WASM `i64` `mc_dec64` Base-$10^{18}$ exact decimal)
and **`rxforge --target=wasm32`** ahead-of-time compilation—avoiding a separate
fourth VM codebase while covering dynamic CLI/Node execution, Asyncify browser
UI Workers, and compiled WebAssembly / WASI binaries.

## Built Targets

1. **`rxwasm` (`rxwasm.js` + `rxwasm.wasm` — Engine 4a Dynamic CLI/Node VM)**
   - Built directly from `interpreter/rxvmmain.c` + `librxlean.a` (`MinSizeRel`
     LTO + `emmalloc`, `377 KiB` raw `.wasm` / `145 KiB` gzipped wire size).
   - Executes `.rxbin` closures dynamically (`node rxwasm.js -l <libdir> app.rxbin`),
     supports `__CREXX_VM_*` runtime `GETENV` inquiry, and degrades excluded
     capabilities gracefully with catchable `RXSIGNAL_NOT_IMPLEMENTED` (`12`).
2. **`crexx_ui_vm` (`crexx_ui_vm.mjs` + `crexx_ui_vm.wasm` — Browser UI Worker VM)**
   - Unified onto `librxlean.a` with Asyncify `stdin` suspension (`uiRead`) and
     `stdout`/`stderr` streaming (`uiWrite`) for `web/ui/local-worker.mjs`.
3. **`rxlean_forge_wasm` (`librxlean_forge_wasm.a` — Engine 4b AOT Runtime Archive)**
   - Pairs `rxlean` with the zero-LLVM static `rxvm_forge_package_v1` binder and
     `rxvm_forge_entry_main()` launcher so `rxforge --target=wasm32` and
     `crexx --forge --target=wasm32` link standalone WebAssembly executables
     against pre-forged `librxstdlib_forge_wasm.a` without recompiling the VM:
     - `-o app.js` — Node/CLI executable (`app.js` + `app.wasm`)
     - `-o app.mjs` — ES6 modularized Browser / Web Worker / Node factory
     - `-o app.wasm` — 100% pure zero-JS `wasi_snapshot_preview1` binary

## Run with Wasmtime

With the AOT runtime installed, build and run a standalone WASI module.

```sh
crexx app --forge --target=wasi
wasmtime app.wasm
```

The driver passes `--target=wasm32 -o app.wasm` to `rxforge`. The driver’s
`--target=wasm32` produces a JavaScript launcher and a companion module.
Both builds write `app.wasm`, so use separate directories to keep both.

## Build & Qualify

When the toolchain uses Homebrew’s internal `libexec/emcc`, CMake selects
the matching Homebrew wrapper for linking so it uses the required Python.
Other toolchains use the configured C compiler. To override the launcher,
pass `-DCREXX_WASM_LINK_COMPILER=/path/to/emcc` when configuring the port.

```sh
# 1. Build host SDK (rxas, rxforge, crexx, librxstdlib_forge_wasm.a)
cmake --build cmake-build-release --target rxas rxforge crexx rxstdlib_forge_wasm -j8

# 2. Configure & build WebAssembly runtime targets (stages librxlean_forge_wasm.a
#    and rxwasm.{js,wasm} into cmake-build-release/bin when CREXX_HOST_BUILD_DIR is set)
emcmake cmake -S ports/ui-web-wasm -B cmake-build-wasm -G Ninja \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCREXX_HOST_BUILD_DIR="$PWD/cmake-build-release"
cmake --build cmake-build-wasm -j8

# 3. Run automated Node.js / Worker / pure-WASI CTest qualification
ctest --test-dir cmake-build-wasm --output-on-failure
```
