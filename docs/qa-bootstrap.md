# Bootstrap selection and generation QA

The [build workflow](../.github/workflows/build.yml) keeps three independent
selections for each Linux x64, Apple Silicon, Intel Mac, Windows MSVC and
MinGW profile. A [candidate](../scripts/qa-seed.cjs) can fail without
changing any existing selection.

| Selection | Qualified contents | Candidate lane |
| --- | --- | --- |
| `bootstrap-tools` | The native `rxc-boot` and `rxas-boot` executors. The production Level L build must converge and the bootstrap regressions must pass. | `qa-bootstrap` |
| `bootstrap-library` | The Stage-0 `stage0/bin/library.rxbin` and unlinked Stage-0 BIF/RXAS bootstrap members (`bootstrap-library.json`), isolating Stage-0 tool compilation from ordinary product `lib/rxfnsb` edits without masking product `bin/library.rxbin` rebuilds. | `qa-bootstrap` |
| `compiler-g0` | The frozen GEN-01 research compiler, assembler, linker, generation driver, providers and native VM inputs. | `qa-generations-fresh` |

Both candidate lanes use a Release build with JIT and parser mode disabled.
A production candidate requires no research tree. CMake checks the original
host ABI, version, RXBIN format, instruction catalogue and executable
hashes. Only the stage-zero producer scope uses the approved pair. Current
product compilers, installed tools and native-owner instrumentation retain
their own build inputs.

## What a generation check proves

The [research workflow](../.github/workflows/qa-generations.yml) runs an
independent library compilation probe against G0. The G1 and G2 manifests
record the actual predecessor identity, current source inputs and requested
optimisation level. Each replay verifies the inventory again before running
the consumer. A consumer failure stops the job.

| Lane | Required evidence |
| --- | --- |
| `qa-generations` | Check the selected seed, build missing successive generations, and run the relevant consumers. |
| `qa-generations-reuse` | Replay every supported package on an independent runner. A missing or stale package fails. |
| `qa-generations-fresh` | Build G0 from source, then G1 and G2 in one driver invocation, compare all generated members byte for byte, and execute the SDK consumer on both VMs. |

MSVC has only `rxbvm`. Its qualification ends after the G1 smoke consumer.
It cannot establish the two-VM fixed point. A successful replay establishes
compatibility only. See the [GEN-01 driver contract](../research/level-l/compilers/tests/levelb/generation.md)
for the individual checks. Pull requests touching the driver or its QA
controls receive a [read-only Linux check](../.github/workflows/qa-generation-inputs.yml)
when the research tree exists.

## Review a selection

Run the dedicated candidate lane on `develop`. Review the complete run,
the profile's consumer evidence and the `seed-candidate-<kind>-<profile>`
artifact. The recorded digest identifies the verified registry object.
Neither CI nor an ordinary push updates the selection.

Inspect the current selection locally. The profile names are
`linux-x86_64`, `macos-arm64`, `macos-x86_64`, `windows-mingw` and
`windows-msvc`.

```sh
node scripts/qa-seed.cjs select --kind bootstrap-tools --profile linux-x86_64
```

Only after explicit approval, use an authenticated GitHub CLI and the
reviewed run and digest. Set `previous` to the existing digest or `none`
for a first selection.

```sh
node scripts/qa-seed.cjs promote --kind bootstrap-tools --profile linux-x86_64 \
  --run "$run" --digest "$digest" --previous "$previous"
```

The command checks the successful workflow, branch, attempt, commit,
profile, digest and current compatibility before atomically writing
`.github/qa/approved-seeds.json`. Review that change through the ordinary
repository process. The command performs no commit or publication.
Use `compiler-g0` for a research selection. Its driver and provider
interface are validated independently of the production pair.

An unselected slot uses the ordinary source-keyed package or builds from
source on a miss. A selected slot must restore the exact approved digest.
Missing, incompatible, unauthenticated or altered inputs fail the job.
Use a dedicated candidate lane to qualify a replacement. Local builds
without a QA import remain independent of the registry.

## Developer builds

Run `node scripts/crexx-dev.cjs fetch-tools` to download compatible packages.
The download requires Node.js, Git, the GitHub CLI with package access and
ORAS. To reuse a local build or a trusted installed bootstrap, add
`--from-build <dir>` or `--from-bootstrap <dir>`. The helper checks the host
manifest, including the file list, hashes, architecture, ABI, RXBIN format
and RXAS catalogue. Keep the selected tools until you need a newer version.
Run `node scripts/crexx-dev.cjs refresh --tools` to refresh them.

| Task | Command | What runs |
| --- | --- | --- |
| Check book examples and contracts | `node scripts/crexx-dev.cjs docs --offline` | The host tools compile and run the documented snippets. CTest checks the Unicode and Level B contracts. |
| Change an application | `node scripts/crexx-dev.cjs app-fast --run-tests --offline` | The examples use the verified host compiler, linker and VM. The build prepares application bytecode and the native providers it needs. CTest runs the application checks. |
| Change a library | `node scripts/crexx-dev.cjs lib-dev --target rxfnsg --offline` | The imported compilers build the library and required local dependencies. |
| Work on a compiler | `node scripts/crexx-dev.cjs compiler-debug --target rxc rxas rxlink` | The selected source targets build in a separate Debug directory. |

Add `--plan` to preview a command. In an IDE, select a matching configure
preset before building. For example, `cmake --preset app-fast`,
`cmake --build --preset app-fast` and `ctest --preset app-fast` build and check
the example group. The docs preset needs only configure and CTest. Use the
helper for the additional book programs. The library and compiler build
presets let you select individual targets. Run their relevant tests with
`--test <regex>` after preparing the inputs they need.

Use `node scripts/crexx-dev.cjs clean app-fast --plan` to preview removal
of the managed example directory. The other selections are `docs`,
`lib-dev`, `compiler-debug`, `cache` and `all`. Omit `--plan` to apply the
selection. The ordinary Debug and Release directories are separate.
