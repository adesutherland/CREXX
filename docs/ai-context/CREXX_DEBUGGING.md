# crexx Debugging Workflow

When investigating compiler bugs, follow this exact workflow to isolate the issue:

### 1. The Build Step
Always ensure the compiler is built before testing.
Command: `cmake --build cmake-build-debug` (or standard cmake build dir).

### 2. AST Verification (-d2)
If a bug involves parsing, scoping, or grammar logic, dump the AST.
Command: `./rxc -d2 <test_file.rexx>`
*Analysis:* Look at the tree output to ensure the Lemon parser (`compiler/rxcpbgmr.y` or `rxcpopgr.y`) pushed and popped scopes correctly and attached the right variable nodes.

### 3. Symbol Table / IR Verification (-d3)
If the AST is correct but the emitted assembly is wrong, dump the compiler internals.
Command: `./rxc -d3 <test_file.rexx>`
*Analysis:* Trace the variable lifecycle and verify the register allocation before it hits the `rxas` assembler.

For native flow/inlining diagnosis, staged `-d1` AST output shows held
`[NR26 skip-store]` when an assignment store is omitted and
`[NR26 source: symbol]` when a read uses a substituted source. Follow both
markers through copy chains: a later read must use the effective RHS, not an
unmaterialized capture named in the authored tree. Printing these existing
fields requests no new analysis. Parsing-only `-dp` snapshots precede flow
annotation and remain unchanged.

### 4. Running the Code
To test end-to-end execution:
1. Compile: `./rxc test.crexx` (produces `test.rxas`)
2. Assemble: `./rxas test.rxas` (produces `test.rxbin`)
3. Execute: `./rxvm test.rxbin`

### Compiler time versus project selection

Measure these separately. Capture the wrapper command and actual child `rxc`
argv, tool hashes, source hashes, elapsed/user/system time and maximum RSS in a
scratch build. A full-CPU sample in inline preparation is not proof of an
infinite loop; inspect its leaf frames. Repeated
`ast_declares_local_contract()` body walks were one scaling mechanism; imported
source optimization and unused-import namespace analysis are distinct work.
Use ordinary profiling-off Release with optimization enabled for comparisons.

Project logs distinguish a whole-project hit, member hits, selected compile
wave, link barrier and publication. `WAVE ... jobs=N` counts selected members,
not the concurrency bound. For an unexpected selection, first compare member
action inputs, then run the captured member command with
`--check-project-dependencies path` in place of `--project-dependencies path`.
Zero means the retained dependencies are current; a nonzero result forces a
compile. The check does not compile bodies. Use `--import-resolution-report`
on an actual compile to inspect candidate precedence, without treating that
observe-only JSON as a dependency manifest.

Test an unchanged repeat, an independent body edit, an imported body/contract
edit, a namespace/discovery change and changed options/tools. An imported body
edit may require consumers to recompile even when signatures are unchanged.
Keep fixtures outside the installed package/source checkout. The maintained
`project_dependencies` and `crexx_project_build_contract` tests cover this
protocol; build their `CREXX_PREP_TARGETS` before a focused CTest invocation.

Always redirect verbose builds and `rxc -d*` stdout/stderr to a temporary log
and inspect bounded slices. Preserve the complete log for attribution.

### QA preparation dependencies

Reproduce a QA-tier failure in a fresh build directory with the failing
`qa-*` target. A full `all` build can hide missing tier prerequisites by
building helpers that `qa-prep-*` never requests. Hand-written CMake-script
tests must declare their tool and fixture producers in `CREXX_PREP_TARGETS`;
passing `$<TARGET_FILE:...>` to `add_test()` only supplies a path. Keep these
dependencies with the owning tests so changes to their scheduling labels also
move their preparation requirements. In particular, the four RXBIN feature
contract tests need `mutate_rxbin_feature` before comprehensive QA runs.
Include `execute_process()`'s `RESULT_VARIABLE` in failure messages so launch
errors remain visible even when the child produces no stdout or stderr.

Runtime fixtures that read stdin must supply an explicit input file. An IDE can
keep its parent stdin pipe open indefinitely; terminal/CI EOF is not a portable
test assumption. Use an empty file for deterministic EOF, keep real input in
the fixture where needed, and declare a generous CTest timeout as hang protection.
The negative Classic syntax helper applies this rule to the PULL error tests
without changing their error, source-location or prior-output assertions.

### CTest Result Contracts

Do not use `PASS_REGULAR_EXPRESSION` to represent an expected process failure.
CMake deliberately ignores an ordinary nonzero exit code when that property
matches. Expected-negative runtime tests must use the checked runtime helpers in
`cmake/CrexxLinkedRuntime.cmake`, specifying the exact nonzero exit code,
required output, forbidden output, and a concise failure description. A valid
negative test prints, for example:

```text
EXPECTED FAILURE: SIGNAL ERROR at bytecode address 15, exit code 3; test passed
```

The `crexx_expected_failure_contract` CTest proves that the assertion helper
accepts the specified failure and rejects unexpected success. Existing positive
tests that still use `PASS_REGULAR_EXPRESSION` are covered by the serialized
`ctest_pass_regex_exit_contract`: their normal registration validates output,
and the contract independently executes them and requires exit code zero. This
audit intentionally adds time to a full CTest sweep and prevents a matched
success marker from masking a later process failure.

Verbose CTest output also lists `CREXX_DIAGNOSTICS=raw` for compiler tests. That
is the deterministic machine-readable diagnostic mode used by golden tests, not
an error indication.

### 5. RXPP And Source-Map Diagnostics

For `.rxpp` problems, split the pipeline before changing compiler C code:

1. Run `rxpp` directly and inspect the generated `.crexx`.
2. RXPP emits `options ... srcmap` by default. Compile the generated file with
   `rxc --diagnostics raw` and check for `SRCMAP_MALFORMED` or
   `SRCMAP_UNBALANCED` before debugging normal parser/validator behavior.
3. Confirm literal `@` is escaped as `@@` in default srcmap mode. Only explicit
   `##CFLAG nosrcmap` output should preserve literal `@` unchanged.
4. For macro diagnostics, check whether the innermost generated token is inside
   a nested `@...{ ... @}` span. `rxc` intentionally chooses the narrowest
   enclosing source-map span.

Focused coverage:

```sh
ctest --test-dir cmake-build-release -R 'rxc_srcmap|rxpp_(smoke|srcmap|diagnostics|diagnostic_catalogs)' --output-on-failure
```

See `docs/ai-context/RXPP_PREPROCESSOR.md` for the marker syntax and component
layout. For RXPP warning/error text, set `CREXX_DIAGNOSTICS=raw` to inspect the
stable `RXPP_*` code and parameters before checking localized wording.

### 6. Isolating Assembler Keyhole Optimiser Bugs
If generated `.rxas` looks correct but the `.rxbin` or disassembly looks wrong,
compare assembler output with and without the keyhole optimiser:

```sh
./rxas -n -o test_noopt test.rxas
./rxas -o test_opt test.rxas
./rxdas -o test_noopt.dis test_noopt.rxbin
./rxdas -o test_opt.dis test_opt.rxbin
diff -u test_noopt.dis test_opt.dis
```

`rxc -n` disables compiler optimisation when compiling source REXX. `rxas -n`
specifically disables the assembler keyhole optimiser. Use `rxas -n` when the
assembly input is already known and the question is whether peephole rules,
instruction-flow metadata, or hidden register-use handling changed the bytecode
incorrectly.

### 7. RXDB Trace Debugger

`debugger/rxdb.crexx` is the early Level B debugger prototype. It now delegates
source lookup, ASM instruction decoding, module/procedure lookup, breakpoint
enable/disable, and default trace filtering to `rxfnsb.trace` classes:

- `.tracecontroller`
- `.tracecontext`

Debugger presentation lives outside the runtime library in
`debugger/rxdb_gui.crexx`, which exposes `.rxdbtextgui` for banners, prompts,
ANSI cursor control, and plain text output.

The default `rxdb` UI still uses ANSI cursor control. For log-friendly or
LLM-readable output, run:

```sh
rxdb llm
```

`text` and `plain` are accepted aliases. The text mode is intentionally a
small prototype surface for debugging the trace runtime without escape
sequences. `llm` mode batches Enter-driven stepping in groups of 50 trace
events and prints that policy in the banner and running prompt.

RXDB is experimental for the Release 1 beta line. Keep automated coverage to a
small launch/usage smoke test until the debugger command model and UI contract
are promoted into release scope.

The certified `TRACE` compiler exit also has a log-friendly `TRACE LLM` mode.
It writes escaped JSON-lines-style records through the trace runtime and can be
combined with `TO STDERR` or `TO FILE expr` when debugger automation needs a
separate trace stream.

See `docs/ai-context/CREXX_TRACE_REQUIREMENTS.md` for the TRACE compatibility
target, current implementation status, output formats, and enhancement roadmap.

Keep watch-value reads in the interrupt handler unless the VM exposes a
frame-safe abstraction: `metalinkpreg` must inspect the interrupted child frame,
and moving that operation behind an ordinary method call changes the frame being
linked. The shared `rxfnsb.trace` controller should own metadata lookup and
target selection; generated/debugger handlers should limit themselves to the
unavoidable frame-local register link and then hand the value back to the
shared trace runtime.

### 8. High-Risk Compiler Change Checklist

For broad compiler work such as new source syntax, type-system changes,
metadata changes, reference/value ownership, or inliner behaviour, treat the
work as a staged pipeline change rather than a single parser patch.

Process lessons:

* Start with the smallest semantic slice that is executable end to end. For the
  reference work, RXAS/VM operations and generated-code contracts came before
  public Rexx syntax; explicit `reference` / `dereference` / `snapshot` syntax came before
  live member/index sugar through references.
* Keep deferred language surface explicit in docs and tests. If `itemsRef[i]`
  or `listRef.add()` is not implemented yet, say so in the working design and
  avoid writing positive tests that accidentally rely on it.
* Update every compiler layer that knows about a new type or AST node: scanner
  tokens, Lemon grammar, AST node names, AST clone/free helpers, symbol copy
  helpers, fixed-point validation, promotion rules, emitter register planning,
  RXAS emission, optimiser/inliner gates, metadata stringification, and
  diagnostics.
* Composite type metadata usually needs both value and target sidecars. A plain
  `TP_REFERENCE` or `TP_OBJECT` enum is not enough when diagnostics, metadata,
  assignment checks, and `<typeof>()` must preserve the referent class, array
  dimensions, or nested type information.
* Add source-level positive tests and negative tests together. Boundary errors
  are part of the contract, not cleanup work.
* Run the affected feature through noopt and opt using product `rxvm`, and
  linked optimized runtime paths. Add the narrow `rxbvm`/`rxtvm` dispatch
  contract when the change touches dispatch or execution-image preparation.
  Optimizer or linker-only failures are common
  when metadata, imports, inlining, or register lifetimes change.
* Use ASAN for ownership-sensitive changes. In sanitizer build trees, build the
  test helper explicitly when needed:

  ```sh
  cmake --build cmake-build-asan --target crexx_test_driver
  ```

* Build broad generated prerequisites explicitly with
  `cmake --build <build-dir> --target qa-prep-linked-opt-runtime` before linked
  optimized tests. CTest no longer starts that build, so a missing-artifact
  failure means the preparation stage was omitted or failed.

Reference source-syntax lessons:

* The grammar has several expression spines. Prefix syntax such as
  `reference target`, `local = dereference ref`, and `snapshot ref` must be added to normal, command,
  and concatenation expression paths as appropriate, not only one convenient
  rule.
* Adding keyword trap productions can create large Lemon conflict spikes. Prefer
  the smallest grammar surface that parses the accepted forms and lets ordinary
  diagnostics handle rejected forms.
* `reference target` must validate that the operand is aliasable storage, not a
  temporary value expression. It must also reject references-to-references until
  nested reference policy is deliberately designed.
* Source `snapshot ref` is the deep-copy operation. It should preserve ordinary
  value copy semantics and should be the required spelling when passing a
  reference where a plain `.T` is expected. Source `local = dereference ref` is
  a scoped live link; it should emit `linkref` plus compiler-managed `unlink`
  at scope exit. Do not confuse source `snapshot` with the RXAS `deref`
  mnemonic, which remains the VM deep-copy instruction.
* `<refvalid>(ref)` is only a validity preflight. Invalid use must still raise the
  VM's catchable `REFERENCE_INVALID` signal through operations such as `deref`,
  `linkref`, and `setref`.
* When emitting `mkref` from a linked child expression, append the child cleanup
  after the `mkref` instruction. Cleaning up first can unlink attribute/array
  storage before the reference is made.
* Treat references as rare on hot paths. Avoid making ordinary scalar/object
  operations chase references implicitly; use explicit opcodes such as `mkref`,
  `deref`, `linkref`, `setref`, and `refvalid`.
* Inline import/export is a danger area. Reference operations and
  reference-typed symbols should fail closed. Mutating methods and factories
  should not be blanket-disabled just because they write class attributes; rely
  on the inliner's live-receiver, cleanup, and portable-attribute-shape checks so
  existing object/member optimisations and compiler exits keep working.
  Shared semantic eligibility rules belong in `inline_analyse_callable_eligibility()`;
  keep local-inlining gates and metadata-export gates as thin callers around
  that helper so the safety scan does not drift.
* Inlining can accidentally extend stack/local lifetime. A callable that returns
  an object containing reference attributes can hide a weak reference to one of
  its own locals; inlining that callable into the caller can make the local
  survive long enough that `<refvalid>()` disagrees between opt and noopt. Reject
  reference-bearing return classes for now and keep opt/noopt iterator lifetime
  tests paired.
* Top-level executable assignments synthesize implicit `main`. In a file with
  an explicit `main: procedure`, initialize namespace-exposed globals inside
  `main` or another procedure rather than adding executable top-level
  assignments.

Useful focused commands from the reference source slice:

```sh
cmake --build cmake-build-debug --target rxc rxas rxvm library compiler_exit_bin crexx_test_driver
ctest --test-dir cmake-build-debug -R 'reference_source_' --output-on-failure
ctest --test-dir cmake-build-debug -R 'reference_(iterator|generated|source)|type_ops|arg_semantics_(scalar|array|object)|object_reference_regression|inline_test_ref_|inline_ref_array_count|inline_test_block_expr_live_sibling' --output-on-failure
cmake --build cmake-build-asan --target rxc rxas rxvm library crexx_test_driver
ctest --test-dir cmake-build-asan -R 'reference_source_|reference_(iterator|generated)' --output-on-failure
```

For unexpected project-wide selection, inspect whether a synthetic binary
signature is importing an unrelated same-namespace extension. In particular,
`node_to_type` can call `ensure_class_imported` before the module's class stubs
exist. The scoped binary forward-declaration inventory in `rxcpfunc.c` prevents
that temporary registry gap from creating an application dependency. Keep this
separate from actual imported-body dependencies and from inline eligibility cost.
Use `binary_forward_dependencies` and `project_dependencies`, then
`crexx_project_build_contract`, after building their declared prep targets.
The first regression should fail against the old compiler at the unused-source
body edit, not merely run more slowly. Compiler environment presence matters:
unset and present-empty `RXCP_DISABLE_EXIT` have different semantics.

### 9. Known Build and Platform Issues
When encountering unusual build or execution errors on new platforms (e.g., macOS ARM, Windows), keep these documented issues in mind:
*   **OpenSSL Resolution:** If CMake cannot find OpenSSL on macOS or Linux, ensure `CREXX_FORCE_SYSTEM_OPENSSL` is correctly handled. In `lib/plugins/socket/CMakeLists.txt`, hardcoded MSYS2 paths (`C:/msys64/...`) must be protected by an `if(WIN32)` check to prevent them from breaking path resolution on other OSs.
*   **Massive Memory Leaks / Explosions (50+GB):** If the compiler (`rxc`) or assembler unexpectedly consumes gigabytes of memory and hangs, suspect a failure in `file2buf` (`platform/platform.c`). Endpoint security tools (like ThreatLocker) or stream abstractions can cause `ftell()` or `fseek()` to fail, returning `-1`. If this `-1` is cast directly to a `size_t` without error checking, it overflows to `SIZE_MAX`. A subsequent `malloc(*bytes + 2)` wraps around to `1`, and `fread()` then performs a massive heap buffer overflow trying to read `SIZE_MAX` bytes, corrupting allocator headers and causing the OS to infinitely allocate memory. Always ensure `ftell()` is stored in a signed integer (e.g., `long`) and checked for errors (`< 0`) before casting to `size_t`.
*   **Allocation Panic Diagnostics:** Core tools use the shared `RX_PANIC_OOM` / `RX_REPORT_OOM` helpers from `platform/platform.h` for unrecoverable allocation failures. The panic output includes the allocation operation, requested byte count, source file/line/function, `errno`, process id, and best-effort system memory status. On Windows this includes commit available to the current process from `GlobalMemoryStatusEx`, system commit total/limit/available from `GetPerformanceInfo`, physical memory, page-file total, virtual memory, and memory-load values; use these fields to distinguish a genuinely unreasonable request from process commit headroom or system-wide commit pressure during parallel builds.
