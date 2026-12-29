# crexx Debugging Workflow

When investigating compiler bugs, follow this exact workflow to isolate the issue:

### 1. The Build Step
Always ensure the compiler and required stage prerequisites are built before testing.
Command: `cmake --build cmake-build-debug` (or standard cmake build dir).
Note: `./rxc`, `./rxas`, `./rxdas`, and `./rxvm` examples below assume the working directory is `<build-dir>/bin`; from the repository root, invoke `<build-dir>/bin/<tool>` instead.

### 2. AST Verification (-d2)
If a bug involves parsing, scoping, or grammar logic, dump the AST and parser trace.
Command: `./rxc -d2 <test_file.rexx>`
*Analysis:* Classic and typed parsing/scoping have separate owners: leading `options` clauses use `compiler/rxcpopgr.y` (`rxcpopar.c`), typed Level B/G uses `compiler/rxcpbgmr.y` (`rxcpbpar.c`), and Classic Level C uses `compiler/rxcpcgmr.y` (`rxcpcpar.c` and `rxcp_classic_*`). Check that the owning frontend pushed and popped scopes correctly and attached the expected AST and variable nodes.

### 3. Symbol Table / IR Verification (-d3)
If the parsed AST is structurally sound, inspect validation convergence and pre-emission symbols.
Command: `./rxc -d3 <test_file.rexx>`
*Analysis:* `-d3` prints per-iteration validation snapshots (and runs syntax-sugar idempotency checks in `rxcp_val_orch.c`), followed by the `STAGE_FINAL` AST and symbol-table dump after AST optimization and typed flow analysis (`compiler/rxcpmain.c`). Because `STAGE_FINAL` runs prior to emitter register allocation, `-d1`/`-d2`/`-d3` symbol dumps do not yet carry allocated VM register numbers—inspect the emitted `.rxas` (and `.meta` records) to verify final register assignments.

Note: held `[NR26 skip-store]` and `[NR26 source: symbol]` `-d1` flow-substitution
annotations belong only to the dormant compiler experiment under `research/rxc/`,
not to production `compiler/`. Parsing-only `-dp` snapshots stop after frontend
parse/source preparation before validation and flow analysis.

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

For a single-source `--program` without `--import-rxas`, check the product
key first. A miss rebuilds the program with ordinary `rxc` arguments. The
member directory should contain neither a snapshot nor an action stamp.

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

Redirect verbose builds and `rxc -d*` stdout/stderr to a `mktemp` scratch file,
inspect bounded diagnostic slices, and delete exact task-created scratch files
after diagnosis (for example via Python `Path(path).unlink(missing_ok=True)`;
never archive diagnostic logs in Git).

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
accepts the specified failure and rejects unexpected success.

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
./rxdas -o test_noopt test_noopt.rxbin
./rxdas -o test_opt test_opt.rxbin
diff -u test_noopt.rxas test_opt.rxas
```

(`rxdas -o <stem>` always appends `.rxas` via `openfile(..., "rxas", ...)`; omit
`-o` and redirect stdout if a custom filename extension is preferred.)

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

`text` and `plain` are accepted aliases for escape-free text output. `text` and
`plain` default to stepping `1` filtered trace event per Enter, whereas `llm`
mode batches Enter-driven stepping in groups of `50` filtered trace events and
prints that policy in the banner and running prompt.

RXDB is experimental for the Release 1 beta line. The packaged command uses
the Stage 1 Rexx assembler and linker. It assembles the debugger and GUI at
the default O1 level, links the runtime modules they reference, and strips
their source metadata. It uses `rxcpack` and `rxvml` to build the
executable. On interactive startup it uses
`rxfs..loadpath()` to load the adjacent `library.rxbin` before it records the
first client module number. This makes the full Level B library available to
late-loaded clients while keeping library modules outside the stepping range.
The packaged command links the filesystem provider statically. A bytecode
launch under `rxbvm` can supply `rxfs.rxplugin` explicitly. The `l` command
accepts a positive module number as success and reports a load error for
zero or a negative status.

The `rxdb_stage1` check compiles the GUI first, assembles it with `rxas -n`,
and uses that image as a compiler import for `rxdb.crexx`. Both compiles
also use the staged Level B library and compiler exits. The check assembles
the debugger with `rxas -n` and uses `rxlink` to retain source metadata in
the linked image. The two unoptimised modules retain the register TRACE
events that O1 omits. The check resolves each event to its source clause,
then steps a client assembled at O1 through a library call and return in
both the Stage 1 image and the packaged debugger. The `rxdb_usage_smoke`
check covers the packaged help text.

The certified `TRACE` compiler exit also has a log-friendly `TRACE LLM` mode.
It writes escaped JSON-lines-style records through the trace runtime and can be
combined with `TO STDERR` or `TO FILE expr` when debugger automation needs a
separate trace stream.

See `docs/ai-context/CREXX_TRACE_REQUIREMENTS.md` for the TRACE compatibility
target, current implementation status, output formats, and enhancement roadmap.

Keep watch-value reads in the interrupt handler unless the VM exposes a
frame-safe abstraction: `linkparent` must inspect the interrupted parent/client
frame, and moving that operation behind an ordinary procedure or method call
changes the frame being linked. Currently, `debugger/rxdb.crexx` scans
`.meta_reg`, `.meta_const`, and `.meta_clear` watch metadata directly via
`metaloaddata` inside `stephandler` and links/prints watched registers inline;
if watch metadata resolution is factored into `rxfnsb.trace` later, keep the
unavoidable `linkparent` register borrow in the direct interrupt handler.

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
* Use ASan for ownership-sensitive changes via the maintained runner
  (`tools/asan-run.sh`; see `docs/ai-context/CREXX_ASAN_TESTING.md`). Raw
  `cmake --build` / `ctest` commands against a sanitizer tree are reserved for
  diagnosing or bypassing a broken runner, and fresh build trees require explicit
  staged prerequisites (such as `library`, `compiler_exit_bin`,
  `crexx_test_driver`, or the owning `qa-prep-*` target) for generated fixtures.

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
  a scoped live link; it emits `reflink` plus compiler-managed `unlink`
  at scope exit (and writes mutate through that `reflink`-aliased local register,
  as `setref` is retired in `RXAS 1.0`). Do not confuse source `dereference`
  with `refcopy`, which is the `RXAS 1.0` snapshot/deep-copy instruction.
* `<refvalid>(ref)` is only a validity preflight (paired with `<refsame>()` /
  `refsame` for identity comparison). Invalid dereferencing or copying must still
  raise the VM's catchable `REFERENCE_INVALID` signal through `refcopy` and
  `reflink` (after target lifetime ends via scope `refexpire`, attribute shrink,
  or frame return).
* When emitting `refmake` from a linked child expression, append the child cleanup
  after the `refmake` instruction. Cleaning up first can unlink attribute/array
  storage before the reference is made.
* Treat references as rare on hot paths. Avoid making ordinary scalar/object
  operations chase references implicitly; use explicit `RXAS 1.0` opcodes
  (`refmake`, `refcopy`, `reflink`, `refvalid`, `refsame`, and `refexpire`).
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

Useful focused commands from the reference source slice (stage prerequisites explicitly first in a fresh build tree, and use `tools/asan-run.sh` for the maintained sanitizer pass):

```sh
cmake --build cmake-build-debug --target rxc rxas rxvm library compiler_exit_bin crexx_test_driver
ctest --test-dir cmake-build-debug -R 'reference_source_' --output-on-failure
ctest --test-dir cmake-build-debug -R 'reference_(iterator|generated|source)|type_ops|arg_semantics_(scalar|array|object)|object_reference_regression|inline_test_ref_|inline_ref_array_count|inline_test_block_expr_live_sibling' --output-on-failure
tools/asan-run.sh --profile affected --phase build --build-target rxc --build-target rxas --build-target rxvm --build-target library --build-target compiler_exit_bin --build-target crexx_test_driver
tools/asan-run.sh --profile affected --phase ctest --regex 'reference_source_|reference_(iterator|generated)'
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
*   **Stream and Size-Probe Handling (`file2buf`):** In `platform/platform.c`, `file2buf()` probes file length with `fseek(..., SEEK_END)` and signed `long pos = ftell(file)`. When the initial `fseek(..., SEEK_END)` fails (for example on sequential streams, pipes, or intercepted file handles), `file2buf()` clears the stream error and falls back to incremental `stream2buf()` growth rather than casting `-1` to `size_t`. Seekable reads check `pos < 0` and `(unsigned long)pos > (size_t)-1 - 2` before allocating `(size_t)pos + 2` bytes (preserving the two trailing NUL scanner sentinels), preventing signed-to-unsigned wraparound and heap buffer overflow.
*   **Allocation Panic Diagnostics:** Core tools use the shared `RX_PANIC_OOM` / `RX_REPORT_OOM` helpers (`platform/platform.h`, `platform/oom.c`) for unrecoverable allocation failures. To avoid recursive heap, `stdio`, `strerror`, or locale calls during memory exhaustion, `rx_report_out_of_memory()` formats a bounded 2048-byte stack diagnostic and writes it directly through the unbuffered stderr/host emergency writer, reporting `allocation` (operation), `requested bytes` (byte count or `unknown`), optional `detail`, `source` (`file:line (function)`), and `errno`.
