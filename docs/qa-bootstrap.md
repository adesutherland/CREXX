# Bootstrap selection and generation QA

The [build workflow](../.github/workflows/build.yml) keeps two independent
selections for each Linux x64, Apple Silicon, Intel Mac, Windows MSVC and
MinGW profile. A [candidate](../scripts/qa-seed.cjs) can fail without
changing either selection.

| Selection | Qualified contents | Candidate lane |
| --- | --- | --- |
| `bootstrap-tools` | The native `rxc-boot` and `rxas-boot` executors. The production Level L build must converge and the bootstrap regressions must pass. | `qa-bootstrap` |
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
