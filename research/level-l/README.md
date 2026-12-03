# Level L research

Level L itself lives in [`langtools/`](../../langtools/README.md). Its reusable
SDK lives in [`lib/rxfnsl/`](../../langtools/doc/user-guide.md). This directory
owns experimental algorithms and the [new compiler programme](compilers/README.md),
and retained variants of the graph and RXAS modules used by the experimental assembler. The default build, QA and install use only the supported SDK.

The [toolchain plan](toolchain/PLAN.md#active-strategy) owns comparative
Rexx-in-Rexx, native-kernel and optional LLVM/RXIR research. The llrxas comparative
and self-build stream is paused, with generated-worker benefit open and exact
convergence qualified only on its frozen 66-module cohort. Its retained
[comparison contracts](toolchain/PLAN.md#comparative-research) and
[experiment guide](toolchain/experiments/common/README.md) distinguish portable
controls from historical source-pinned arms. The separate
[RXIR prototype](rxir/README.md) remains a bounded development executable;
self-contained static LLVM/MLIR RXPA delivery is an open outcome. Capabilities
may differ between providers without requiring full backend parity.

[PLAN.md](PLAN.md) retains the language/parser research contracts and open criteria.
The [compiler plan](compilers/PLAN.md) and [Classic conformance profile](compilers/doc/levelc-conformance.md#instruction-profile)
own C-first delivery. Both research compilers are Level B consumers of Level L;
proper B/self-hosting remain separate work. Classic INTERPRET uses the implemented
optional C frontend/IR runtime; its known limits and qualification are explicit.

The broader research compares lexer/parser algorithms and shared structures.
Read [SURFACE.md](SURFACE.md) for authored rules, [SEMANTICS.md](SEMANTICS.md)
for meaning, [MATH.md](MATH.md) for proofs and limits, [AUDIT.md](AUDIT.md) for
coverage, and [SOURCE-AUDIT.md](SOURCE-AUDIT.md) for external source provenance.
Pika and Squirrel remain experimental; the installed generator does not silently
select them. Research conclusions are conditional on admitted profiles and
corpora, not claims of universal parser complexity or production readiness.

`src/` contains experimental implementations only. Runners read canonical SDK
sources and the built Level L frontend; there are no source aliases. `cases/`
contains maintained consumers and independent oracle code; `cases/fixtures/`
contains their named inputs. Authored specs, grammars and licensed source data
remain where their consumers use them.

Run a focused experiment against an existing native build, for example:

```sh
CREXX_BIN_DIR="$PWD/cmake-build-debug/bin" research/level-l/run-toolkit.sh opt toolkit
```

Runners own temporary build/output directories and delete them on exit. Oracle
scripts compare maintained fixtures by default; an explicit `--update` is for
reviewed fixture changes. Do not store logs, raw samples, receipts or per-run
hash bundles in this tree. Current conclusions belong in the owning plan or
contract; full programme and platform gates stay open until verified.
