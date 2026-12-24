# Frozen Level L research: target-grammar generation

These sections describe the retained research source before its separation from
the production SDK. They are historical design contracts, not current build,
installation or qualification instructions. The former target-IO integration and
experimental native inline commands are unavailable in the production toolchain.
See the [research boundary](../../PLAN.md) and the
[production Level L guides](../../../../../langtools/README.md).

## CMake persistence and atomic publication

Use boolean `REUSE_LEXER=ON` for `generate.cmake`. Derive one private cache
location from `OUTPUT`; do not accept a freely shared cache path. The research
C grammar and optional target RXAS grammar opt in. Global, user and bootstrap
caches stay disabled by default. The persistent ignored-build artifact is owned
and cleaned by its generation target; it is not a log, receipt or retained
diagnostic bundle.

For `REUSE_LEXER=ON`, lock the canonical output producer and its derived cache before reading,
generating or publishing. Use unique owned staging, never another invocation's
`.tmp`. A missing cache is not an output prerequisite and must not force an
otherwise up-to-date generation command to run. Maintain one output producer.
Reuse-disabled generation still uses unique staging and atomic rename, without
shared cache state or a persistent cache lock.

The private manifest records SHA256 of the actual `rxlang` executable, or the
ordered VM plus linked-image pair, the wrapper identity and capsule checksum.
The prepared RXAS grammar build may instead pass its checked
`generator.identity` as the wrapper's generator fingerprint. That identity
hashes the maintained Level L source closure, library/SDK images, seed compiler,
assembler, VM and C packer, the native C compiler and flags, RXPA shim, the
compiled `rxlinkmain` object and `rxdaslib`. It deliberately omits the separate
inline-service object: generation invokes ordinary `rxlink -s` without an
inline-service selection, and that path returns before entering the service.
An inline-service-only relink therefore may reuse a capsule; changing the
linker main object or any listed dependency invalidates it. Callers without a
prepared identity retain the exact executable fingerprint contract.
The `.rxl` source is not the persistence key: parser-only edits must be able to
reuse matching lexical construction after fresh full admission.
Reuse assumes unchanged generator/stamp artifacts. A normal post-commit version
relink can change seed-tool hashes and the actual executable fingerprint, causing
an intentional miss even when lexical semantics did not change; reuse across
such artifact changes is not promised.

Run generation and validation entirely before publication. Failed generation
changes neither prior output nor cache. Replace staged cache data and manifest
atomically per file, with the manifest last as commit marker; an interrupted or
inconsistent pair is a miss on the next invocation. Do not rewrite an equal
capsule or equal generated output. Publish changed output atomically as the real
product. The prepared RXAS grammar, bootstrap L1/L2 syntax and Unicode lexer
each own a successful-generation stamp and the generated RXAS as its byproduct,
then assemble that RXAS in a separate rule.
An equal RXAS therefore does not force reassembly, while the success stamp
prevents repeated no-op generation after a relink. Non-Ninja generators run a
cheap missing-byproduct guard because Make does not rebuild an absent RXAS from
an intact success stamp; that guard uses the same generation owner only when
the file is absent. A cache
may remain independently valid if final output publication is interrupted;
there is no claim of a multi-file filesystem transaction across all products.

The approved narrow build policy defaults only the single maintained RXAS
grammar owner to four workers, through
`CREXX_RXAS_GRAMMAR_LEXER_WORKERS=4`; set this option to zero for serial
construction. This selected owner has same-source serial/worker RXAS and
capsule parity; it does not qualify a parallel default for other grammars.
The snapshot cap admits at most
61,662–61,665 NFA states, depending on class count,
while the ordinary NFA allowance is 65,536; a general worker default would
reduce the admitted domain. Concurrent four-worker generators each own their
worker contexts, NFA copies and scratch. Evaluate aggregate build scheduling
separately from one generator's elapsed time and resident memory; neither the
packet cap nor the generation byte allowance bounds process memory.

