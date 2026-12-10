# RXAS Human Instruction Reference

This folder is the human-focused `RXAS 1.0` (`RXBIN 008`) reference. It is
intentionally separate from `docs/ai-context` implementation notes and from
machine-generated VM metadata tables.

Every source-accepted `RXAS 1.0` mnemonic is documented here with exact opcode
forms, signal/panic contracts, and validated RXAS examples.

## Suggested Documentation Model

- Keep this folder as the human-authored source for RXAS semantics.
- Keep `docs/ai-context/RXAS_ASSEMBLER.md` focused on implementation architecture for agents and maintainers.
- Keep `docs/instructions/` as machine/generated instruction metadata.
- Later, teach the VM-spec generator to consume these files or a structured derivative of them, rather than hand-maintaining separate prose in multiple places.

## Current Inventory (`RXAS 1.0` / `RXBIN 008`)

- Total ISA opcodes in `binutils/include/rxops.h`: 530 (`0x0000..0x0211`)
- Source-accepted unique mnemonics: 333
- Source-accepted opcode/form rows: 527
- Documented unique mnemonics: 333 (100% 1-to-1 coverage)
- Documented opcode/form rows: 527 (100% 1-to-1 coverage)
- Authoritative database: `binutils/include/rxops.h`, filtered by
  `rxop_is_source_mnemonic()` in `binutils/include/rxdefs.h`
- Human-readable inventory source: `rxas -i`, which applies the same filter

### Excluded Internal Opcode Rows

The reference documents only mnemonics accepted in RXAS source. Out of the 530
entries in `binutils/include/rxops.h`, `rxop_is_source_mnemonic()` excludes the
three internal/runtime-only opcodes `INULL` (`0x0000`), `INTERRUPT` (`0x0131`),
and `IUNKNOWN` (`0x0132`), and any `RESERVED_*` row (none in `RXAS 1.0`). Both
the assembler parser lookup and `rxas -i` apply this exact filter.

### Capability Profile Ranges

`RXBIN 008` carries no container-header feature flags and organizes the
530-opcode `RXAS 1.0` ISA into six contiguous capability ranges:

| Capability | Opcode range | Description |
| --- | --- | --- |
| `RXOP_CAP_CORE` | `0x0000..0x01ae` (`0..430`) | Mandatory core ISA (control, movement, 64-bit integer, float, string, binary, 1-based attributes, stems, references, objects, signals, clock/console) |
| `RXOP_CAP_DECIMAL` | `0x01af..0x01df` (`431..479`) | Arbitrary-precision and hardware/128-bit decimal ISA |
| `RXOP_CAP_FS_IO` | `0x01e0..0x01ea` (`480..490`) | Host file-stream I/O (`fopen`..`ferror`) |
| `RXOP_CAP_NET_TLS` | `0x01eb..0x0200` (`491..512`) | VM-managed TCP socket and client TLS ISA (`sock*`) |
| `RXOP_CAP_CONCURRENCY` | `0x0201..0x0206` (`513..518`) | Provider channel and concurrency ISA (`chanopen`..`chanrelease`) |
| `RXOP_CAP_REFLECTION` | `0x0207..0x0211` (`519..529`) | Module reflection and dynamic loading ISA (`metaload*`, `metadecodeinst`) |

## Source Syntax

- [RXAS Program Syntax](program-syntax.md): source layout, comments, `RXBIN 008` module headers, `.const`, `.task`, procedures, labels, `.line`, jump tables, literals, and metadata.

## Instruction Sections

- [Program Control And Calls](instructions/01-program-control.md): 29 mnemonics
- [Data Movement And Conversion](instructions/02-data-movement-and-conversion.md): 7 mnemonics
- [Integer, Logical, And Boolean](instructions/03-integer-logical-and-boolean.md): 47 mnemonics
- [Floating Point](instructions/04-floating-point.md): 20 mnemonics
- [Decimal And Numeric Settings](instructions/05-decimal-and-numeric-settings.md): 38 mnemonics
- [Strings And Characters](instructions/06-strings-and-characters.md): 34 mnemonics
- [Binary Memory](instructions/07-binary-memory.md): 44 mnemonics
- [Arrays, Attributes, References, And Objects](instructions/08-arrays-attributes-references-and-objects.md): 39 mnemonics
- [I/O, Sockets, Processes, And Time](instructions/09-io-sockets-processes-and-time.md): 46 mnemonics
- [Signals, Breakpoints, And Runtime](instructions/10-signals-breakpoints-and-runtime.md): 17 mnemonics
- [Metadata And Introspection](instructions/11-metadata-and-introspection.md): 12 mnemonics
- [Uncategorized Review](instructions/99-uncategorized-review.md): 0 mnemonics

## Review Notes

- The section grouping is editorial and can evolve as the human reference settles.
- Each mnemonic appears exactly once across the section files; use [Instruction Inventory](instruction-inventory.md) to validate coverage.
- Binary-memory and 1-based attribute forms distinguish mandatory untrappable bounds panics (`RXSC_TERMINAL`) on low-level fixed-offset/typed accessors from trappable `OUT_OF_RANGE` signals on high-level span/insertion/deletion instructions.
