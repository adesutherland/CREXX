# RXAS Human Instruction Reference

This folder is the human-focused RXAS reference. It is intentionally separate from `docs/ai-context` implementation notes and from the historical generated VM-spec instruction chapter.

The reference documents RXAS mnemonics with independently validated examples.
Its remaining coverage gaps are listed below. It can later feed the generated
documentation pipeline.

## Suggested Documentation Model

- Keep this folder as the human-authored source for RXAS semantics.
- Keep `docs/ai-context/RXAS_ASSEMBLER.md` focused on implementation architecture for agents and maintainers.
- Keep `docs/instructions/` as machine/generated instruction metadata.
- Later, teach the VM-spec generator to consume these files or a structured derivative of them, rather than hand-maintaining separate prose in multiple places.

## Current Inventory

- Source-accepted unique mnemonics: 389
- Source-accepted opcode/form rows: 607
- Authoritative database: `binutils/include/rxops.h`, filtered by
  `rxop_is_source_mnemonic()` in `binutils/include/rxdefs.h`
- Human-readable inventory source: `rxas -i`, which applies the same filter

### Excluded Opcode Rows

The reference documents only mnemonics accepted in RXAS source. It deliberately
excludes every database row whose opcode name starts with `RESERVED_`, together
with the internal/runtime-only `INULL`, `INTERRUPT`, and `IUNKNOWN` opcodes.
This is the exact rule implemented by `rxop_is_source_mnemonic()` and used by
both the assembler lookup and `rxas -i`; excluded rows are not omitted merely
because they lack prose or examples. Retired `SIGRET` is excluded because its
opcode 502 remains reserved.

### Skeleton Comparison

The section files contain 379 distinct mnemonic headings covering 585 forms.
The source-accepted mnemonics `pgetf`, `pgeti`, `psetf`, `pseti`, and
`signalorigin` still need human reference sections; they remain supported by
the canonical instruction table.

## Source Syntax

- [RXAS Program Syntax](program-syntax.md): source layout, comments, header directives, procedures, labels, operands, literals, constants, and metadata.

## Instruction Sections

- [Program Control And Calls](instructions/01-program-control.md): 30 mnemonics
- [Data Movement And Conversion](instructions/02-data-movement-and-conversion.md): 7 mnemonics
- [Integer, Logical, And Boolean](instructions/03-integer-logical-and-boolean.md): 44 mnemonics
- [Floating Point](instructions/04-floating-point.md): 24 mnemonics
- [Decimal And Numeric Settings](instructions/05-decimal-and-numeric-settings.md): 46 mnemonics
- [Strings And Characters](instructions/06-strings-and-characters.md): 31 mnemonics
- [Binary Memory](instructions/07-binary-memory.md): 41 mnemonics
- [Arrays, Attributes, References, And Objects](instructions/08-arrays-attributes-references-and-objects.md): 42 mnemonics
- [I/O, Sockets, Processes, And Time](instructions/09-io-sockets-processes-and-time.md): 49 mnemonics
- [Signals, Breakpoints, And Runtime](instructions/10-signals-breakpoints-and-runtime.md): 18 mnemonics
- [Metadata And Introspection](instructions/11-metadata-and-introspection.md): 23 mnemonics
- [Large And Fused Instructions](instructions/12-large-instructions.md): 29 mnemonics
- [Uncategorized Review](instructions/99-uncategorized-review.md): 0 mnemonics

## Review Notes

- The section grouping is editorial and can evolve as the human reference settles.
- Each mnemonic should appear exactly once across the section files; use [Instruction Inventory](instruction-inventory.md) to validate coverage.
- Binary-memory forms require particular care because constant/register forms,
  explicit byte ranges, bounds, and endian behavior differ by instruction.
