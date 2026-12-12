# Level B research compiler

`llrxc-b` compiles Level B source to RXAS 1.0. Its implementation is Level B
seeded with `rxc -x`. A compilation request uses the Level L SDK and explicit
RXBIN 008 imports. It runs without compiler exits, a native source compiler,
the native contract provider or a native optimisation pass.

## Build and try it

From the repository root, use a private build directory in `$build`.

```sh
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Debug \
  -DCREXX_BUILD_RESEARCH_COMPILERS=ON '-DCREXX_RESEARCH_LANGUAGES=B;C;G' \
  -DCREXX_BUILD_TARGET_IO=ON
cmake --build "$build" --target llbcompiler llrxc-b llbclient rrxas llrxlink rxas rxdas rxbvm rxtvm
compiler="$build/research/level-l/compilers/products/llrxc-b"
cases=research/level-l/compilers/tests/levelb
work=$(mktemp -d)
"$compiler" -o "$work/provider.rxas" "$cases/provider.crexx"
"$build/bin/rrxas" --opt-level 1 -o "$work/provider.rxbin" "$work/provider.rxas"
"$compiler" -i "$work" -o "$work/consumer.rxas" "$cases/consumer.crexx"
"$build/bin/rrxas" --opt-level 1 -o "$work/consumer.rxbin" "$work/consumer.rxas"
"$build/bin/llrxlink" -o "$work/example" "$work/consumer.rxbin" "$work/provider.rxbin"
"$build/bin/rxbvm" --no-autoload "$work/example.rxbin"
ctest --test-dir "$build" --output-on-failure -R '^llcompiler_b_'
```

The program prints `42`. Use `-n` to keep source calls and skip semantic
optimisation. Pass ordered import roots as a quoted `-i 'first;second'`.
The CLI publishes the complete output atomically. It returns 0 on success,
1 for an input, compilation or publication error and 2 for incorrect usage.
The optional `ResearchCompilers` install component supplies the selected
command and service alongside the ordinary SDK installation.

## Native provider imports

On a native host, building the filesystem provider also exports its typed
declarations to `bin/contracts/rxfs.rxbin`. With the variables from the
previous example, compile and run a filesystem call as follows.

```sh
cmake --build "$build" --target fs
cat > "$work/fscheck.crexx" <<'REXX'
options levelb
import rxfs
say rxfs..isdir('.')
REXX
"$compiler" -i "$build/bin" -i "$build/bin/contracts" \
  -o "$work/fscheck.rxas" "$work/fscheck.crexx"
"$build/bin/rrxas" -o "$work/fscheck.rxbin" "$work/fscheck.rxas"
"$build/bin/llrxlink" -o "$work/fscheck-linked.rxbin" "$work/fscheck.rxbin"
"$build/bin/rxbvm" --provider-path "$build/bin/providers" "$work/fscheck-linked.rxbin"
```

The program prints `1`. The compiler reads the declaration image through
its ordered import roots. The linker takes only the executable modules.
The VM uses their provider metadata to load `rxfs.rxplugin` from the
provider path. The declaration image is a compile-time input only.

For another host-built provider, `rxpa-contract --rxbin PLUGIN -o FILE`
exports a declaration image and `rxpa-contract --rxas PLUGIN` writes its
assembly to standard output. To reassemble the text, give the RXAS input
file the exact provider ID as its filename, for example `rxfs` with no
extension. `rrxas` uses the full input filename as the module name.

## Binary declarations

An RXBIN 008 module can publish its own exposed procedure definitions.
The compiler also accepts an imported procedure as a native declaration
when its module contains zero instruction words, its exposure and typed
signature name the same procedure, and its provider ID matches the module
name exactly. Ordinary consumers keep their imported stubs private.
Class, interface and member metadata supply the types used for lookup.

On first use, the compiler emits the imported signature with its original
wire types and the required or optional provider declaration. An interface
factory call also records visible native candidates implementing that
interface and selector so that the VM can load them before selecting a
factory. Include roots containing the candidate declarations when compiling
an interface-only caller.

## Service contract

```rexx
options levelb
import llbcompiler
import llir
main: procedure = .int
  source = "options levelb; say 42" as .binary
  job = .llbcompiler..request(source, "", "example.crexx")
  if job.status() <> 0 then do
    say job.diagnostic()
    return 1
  end
  say job.output().text()
  return 0
```

Pass `source, artifacts, filename, budget, nesting, bytes, registers, optimise`.
Only the binary source is required. The default limits are 268435456 work
units, depth 512, 64 MiB per bounded byte store and 65536 registers.
`optimise` defaults to 1. The first query compiles once and restores the
caller’s resource policy. `work()` reports charged units across the request,
including shared graph and inline work. These are structural counts.
`output()` returns a complete `llir..output` with chunks and origin IDs.
Failures return no bytes or chunks. `offset()` counts bytes from zero.
`diagnostic()` includes the logical filename, line, column and source excerpt.

## Ownership and limits

* `levelb.rxl` and `llbfront` own clause recognition, byte spans, typed
  declarations and import binding. `llbsymbols` indexes names and decodes
  standalone and linked images through `llrxbin` and `llrxgraph`. Other
  modules in the declared namespace are visible through the same roots.
  Short class names in imported signatures resolve in the declaring
  namespace first. Qualify ambiguous names in the importing source.
* `llbbody` resolves types, control, calls, references, storage and intrinsic
  operations. Stored attributes require explicit types. The B profile rejects
  C and G directives, tasks, compiler exits and the `PARSE` instruction.
  Source parsing itself uses the frozen Level L grammar.
  Indexed assembly operands borrow the actual array cells for the
  instruction, including writable destinations. The statement then unlinks them.
  Leading `NUMERIC` declarations may mix constants, inherited settings
  and defaults. A trailing comma continues a source clause. A second
  comma before it preserves an argument separator.
* `llbir` builds checked LLIR v2. A single generation of eligible local calls
  uses `llirinline` and maps exposed formals onto actual caller slots.
  The pass retains recursive, variadic, frame-sensitive and unresolved calls
  and limits expansion to small bodies of at most 64 draft operations.
  `llirservices` owns exact folding and control-flow cleanup.
* `llbemit` uses the generated catalogue and `llrxas` to check operands and
  register assignments. The zero-argument mnemonic is `call` with two
  operands. The other fixed forms are `call1` through `call4`.
  `rrxas` owns sealing, and `llrxlink` owns RXI1 splicing.

The pipeline check builds the unchanged B library functions in `length`,
`reverse`, `numeric`, `min` and `max` and the SDK policy module `lllimits`.
The numeric consumer combines inherited settings and retained counted
calls. Its handoff checks cover both linker modes and both concrete VMs.
The scaling check records structural work and output bytes independently
of elapsed time. Release checks each adjacent doubling using the median
of three complete CLI invocations after one warm-up.

The [plan](../PLAN.md) tracks the generation-set checks, complete compiler
self-build, production replacement and wider platform qualification.
