# cREXX Production Compilers (`langtools/compilers/`)

`langtools/compilers/` owns cREXX's Release 1 self-hosted pure-Rexx production
compilers (`rxc`, `rxc-b`, `rxc-g`, `rxc-c`), direct semantic-IR source
interpreters (`rxc-g --run` and `llrexx` / `rxc-c --run`), and reusable
in-memory compilation/execution services (`llbcompiler.rxbin`,
`llgcompiler.rxbin`, `llgdynamic.rxbin`, `llccompiler.rxbin`,
`llcdynamic.rxbin`, `llcbrowser.rxbin`).

Every production compiler and shared support module under this directory is
authored 100% in `options levelb` (`-x`, compiler exits disabled) over the
Level L language-engineering SDK (`lib/rxfnsl/` and `langtools/common/`), with
zero `lemon`, zero `re2c`, zero Python/Node.js build or runtime scripts, and
zero C/RXPA compiler-pass shims. Stage 0 seeds `rxc-b` from raw source using
the hand-written ISO C99 bootstrap compiler in
[`compiler/boot/`](../../compiler/boot/README.md) (`rxc-boot`) and `rxas-boot`,
verified by byte-exact three-generation convergence (`G0 -> G1 == G2`).

Start with the
[**Definitive Compiler Comparison Matrix**](doc/compiler-comparison-matrix.md)
for side-by-side dialect routing, language capabilities, intrinsic vs BIF
rules, fail-closed boundary diagnostics, optimization ownership, and delivered
artifacts across all compilers.

---

## Compiler directory layout and guides

| Component | Commands & Services | Guides |
|---|---|---|
| **Definitive Comparison Matrix** (`doc/`) | All compilers (`rxc`, `rxc-boot`, `rxc-b`, `rxc-g`, `rxc-c`, `rxc-legacy`, plus post-R1 dialect reference) | [Comparison matrix](doc/compiler-comparison-matrix.md) |
| **Stage-0 Bootstrap Level B** ([`compiler/boot/`](../../compiler/boot/README.md)) | `rxc-boot` (build-tree seed tool) | [User guide](../../compiler/boot/doc/rxc-boot-user-guide.md) · [Architecture](../../compiler/boot/doc/rxc-boot-architecture.md) · [Conformance](../../compiler/boot/doc/rxc-boot-conformance.md) |
| **Shared Compiler Support** (`common/`) | `llscalar`, `lltypedimports`, `llsymbols`, `llsrcmap`, `llprojdeps`, `llprojectcli`, `llcompile`, `lldynamicbudget`, `lldynamicobserve` | Shared by `levelb/`, `levelg/`, and `levelc/` with zero upward dialect imports |
| **Level B Infrastructure Compiler** ([`levelb/`](levelb/README.md)) | `bin/rxc` (multi-dialect dispatcher), `bin/rxc-b`, `bin/llbcompiler.rxbin` | [User guide](levelb/doc/levelb-user-guide.md) · [Architecture](levelb/doc/levelb-architecture.md) · [Conformance](levelb/doc/levelb-conformance.md) |
| **Level G Application Compiler & Interpreter** ([`levelg/`](levelg/README.md)) | `bin/rxc-g`, `rxc-g --run`, `bin/llgcompiler.rxbin`, `bin/llgdynamic.rxbin` | [User guide](levelg/doc/levelg-user-guide.md) · [Architecture](levelg/doc/levelg-architecture.md) · [Conformance](levelg/doc/levelg-conformance.md) |
| **Classic Level C Compiler & Interpreter** ([`levelc/`](levelc/README.md)) | `bin/rxc-c`, `rxc-c --run`, `bin/llrexx`, `bin/llccompiler.rxbin`, `bin/llctarget.rxbin`, `bin/llcdynamic.rxbin`, `bin/llcbrowser.rxbin` | [User guide](levelc/doc/levelc-user-guide.md) · [Architecture](levelc/doc/levelc-architecture.md) · [Conformance](levelc/doc/levelc-conformance.md) |

---

## Architectural invariants

1. **Separate Level B and Level G compilers over shared dialect-neutral support:**
   `levelb/` is the static, closed Stage-1 bootstrap and systems compiler;
   `levelg/` is the extensible application compiler; `levelc/` is the Classic
   Rexx compiler. Evolving `levelg/` or `levelc/` never modifies or rebuilds
   Stage-1 `rxc-b`.
2. **Production self-containment (`research/` absent):**
   Default builds, ordinary QA, installed SDKs, and all compiler documentation
   under `langtools/compilers/` and `compiler/boot/` operate with `research/`
   absent.
3. **Single-owner optimization boundary (`#766`):**
   Compilers own source-typed specialization (`evalintconst`, immediate/branch
   selection, `formalborrows`, `switchplan` `.jtable auto`, call-free tiny-leaf
   and single-site exposed-formal `llirinline` excluding zero-formal `.void`
   calls, Level B reflective `VALUE`/`SYMBOL` `.meta`, and Level G passive
   `.traceevent`). Physical register compaction and `RXI1` capsule sealing
   belong to `rxas`, and budgeted cross-module `RXI1` splicing belongs to
   `rxlink`.
