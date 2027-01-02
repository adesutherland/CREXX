# Pure-Rexx Classic Rexx Compiler (`rxc-c` and `llrexx`)

`langtools/compilers/levelc/` implements the promoted Release 1 pure-Rexx
**Classic Rexx (Level C)** compiler (`bin/rxc-c`), standalone direct-IR Classic
COMMAND interpreter (`bin/llrexx`, `bin/llrexx.rxbin`, and `rxc-c --run`),
reusable compiler and dynamic execution service packages (`bin/llccompiler.rxbin`,
`bin/llcdynamic.rxbin`, `bin/llctarget.rxbin`), and prepared embedded browser
source entry (`bin/llcbrowser.rxbin`).

Every module in this directory is authored 100% in `options levelb` (`-x`) over
shared Level L services (`lib/rxfnsl/`, `langtools/common/`, and
`langtools/compilers/common/`) and compiled by `rxc-b` during the standard
product build — with zero `lemon`, `re2c`, Python, or `research/` dependency.

For full documentation, see:

- [Level C user guide](doc/levelc-user-guide.md) — `llrexx`, `rxc-c --run`, and
  `rxc-c` -> `rxas` -> `rxlink` -> `rxvm` workflows, Classic language rules,
  the 95 built-in functions, `INTERPRET` and Rexx source calls, `--provider` /
  `--native` / `--executable` / `--routine` / `--host` options, and `llcbrowser`.
- [Level C architecture](doc/levelc-architecture.md) — `crexx.c` v24 +
  `crexx.c.dynamic` v1 semantic IR, single-body multi-entry procedure ABI,
  protocol proofs, `LCP1` v3 `rxparse.cursor` wire, `CSIG3` signal/call
  inventory, and module-owned immutable catalogues.
- [Level C conformance](doc/levelc-conformance.md) — `LC-I-01..25` instruction
  profile, 95-entry `rxfnsc` runtime binding inventory, practical `TRACE`
  boundary, and qualification limits.
- [Definitive Compiler Comparison Matrix](../doc/compiler-comparison-matrix.md)
  — side-by-side comparison across `rxc-boot`, `rxc-b`, `rxc-g`, `rxc-c`, and
  `rxc`.

## Delivered Products

| Target / Artifact | Role |
| --- | --- |
| `bin/rxc-c` | Packed Classic Rexx compiler and first-switch `rxc-c --run` interpreter (also dispatched via `bin/rxc` for `.rexx` and `options levelc` / `classic` sources). Statically links `fs` and `cstream` providers. |
| `bin/llrexx`, `bin/llrexx.rxbin` | Standalone direct Classic source COMMAND interpreter over `llcgraph`, `rxfnsl-execute` (`llirexecute`), and `rxinvoke` (zero `.rxas`/assembler/linker dependency). |
| `bin/llccompiler.rxbin` | Reusable in-memory `.llccompiler..request(...)` Level B compilation service. |
| `bin/llctarget.rxbin` | Classic target runtime adapter (39 exports bridging generated Classic programs to `rxfnsc`, `library`, `classlib`, and `rxunicode-core`; referenced via RXBIN 009 autoload on `llctarget.mainargs`). |
| `bin/llcdynamic.rxbin` | Optional runtime frontend + semantic-IR executor for compiled Classic applications using `INTERPRET` or automatic `.rexx` source calls (zero RXAS selector/assembler/linker closure). |
| `bin/llcbrowser.rxbin` | Prepared embedded browser/host source entry (`llcbrowser.run`) returning the deterministic `LLB1` completion wire with external filesystem source lookup disabled. |

## Key Source Modules

| Module(s) | Responsibility |
| --- | --- |
| `levelc.rxl`, `llclanguage.crexx`, `llcparse.crexx` | Level L `LFP1` packed UTF-8 DFA (`dfa.states=16384`) + LR(1) grammar, per-worker immutable prepared language owner, and Classic clause/continuation/abuttal layout. |
| `llcir.crexx`, `llcsymbols.crexx`, `llcbifs.crexx`, `llcbindings.crexx`, `llcdiagnostics.crexx` | `crexx.c` v24 + `crexx.c.dynamic` v1 operation registration, 95-BIF catalogue, ordered multi-root `-i` `--provider`/`--native` contract reader (via `common/lltypedimports`), and diagnostic formatting. |
| `llcparseprogram.crexx`, `llcprocedureprotocol.crexx`, `llcsignalprotocol.crexx`, `llcdoprotocol.crexx`, `llcclauseprotocol.crexx`, `llccommandprotocol.crexx` | `LCP1` v1/v3 `PARSE` template packet codec and static protocol verifiers for procedure `FreshShared`/`ConsumedShared`/`Private` eligibility, `CSIG3` signals/delayed `CALL ON`, LIFO `RexxDoState`, clauses, and `ADDRESS` commands. |
| `llcfrontend.crexx`, `llcgraph.crexx`, `llceffects.crexx` | Classic AST lowering to checked semantic IR (`program` and `interpret-group` modes) and Classic effect premises. |
| `llctraceemit.crexx`, `llccallemit.crexx`, `llcrxas.crexx` | Static `RXAS 1.0` selector, practical `TRACE` frame observer (`metalinkpreg`), provider/host call marshalling, and `llctarget.mainargs` autoload emission. |
| `runtime/llctarget.crexx` | Runtime bridge over `lib/rxfnsc/` (`RexxValue`, `RexxClassicContext`, pools, numeric frame sync, `DO`, `PARSE`, `ADDRESS`, and host facade). |
| `dynamic/{llcsource,llcdynamicbifs,llcdynamic}.crexx` | Bounded regular-file source resolver, dynamic BIF/host ports, and `llirexecute` + `rxinvoke` coordinator for `llrexx`, `rxc-c --run`, `llcbrowser`, `INTERPRET`, and `.rexx` source calls. |
| `llccompiler.crexx`, `llccompilecli.crexx`, `llcruncli.crexx`, `llccommand.crexx`, `llrxc-c.crexx`, `llrexx.crexx`, `llcbrowser.crexx` | Service facades and CLI/launcher entrypoints. |
