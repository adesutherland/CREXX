# RXBIN Packed Jump Tables

This document is the durable internal contract for assembler-built jump-table
constants. User-facing RXAS syntax and instruction behavior are documented in
`docs/reference/rxas/program-syntax.md` and
`docs/reference/rxas/instructions/01-program-control.md`.

## Ownership

- `rxas` collects procedure-local `.jtable`/`.jcase` declarations during parsing
  (before label optimization) and resolves, packs, and backpatches one immutable
  `BINARY_CONST` per table during `backptch()` after optional `optimise_labels()`.
- product `rxvm` and both concrete engines (`rxbvm`/`rxtvm`) read the packed
  payload directly: packed table lookup borrows its key bytes without copying,
  while `jumpn` input conversion (`rx_string_to_double` in
  `binutils/include/rxnumparse.h`) copies short numeric strings into a 128-byte
  stack buffer and heap-allocates longer numeric strings before canonicalizing
  to an eight-byte IEEE-754 key.
- `rxdas` decodes the payload, synthesizes a stable table name and case
  labels, and emits reassemblable RXAS.
- Binutils provides `rx_jtable_visit_acph` (`binutils/rxjtable.c`) for checked
  enumeration of hierarchical tables. `rxdas`, the product automatic JIT
  (`interpreter/jit/rxvm_jit_auto.c`), and the standalone research JIT
  (`research/rxvm-jit/`) use it to enumerate keys and validate targets against
  module/procedure instruction boundaries.
- Shared format constants, hashes, `rx_jtable_select_auto()`, and the
  `rx_jtable_visit_acph()` declaration belong in `binutils/include/rxjtable.h`;
  little-endian byte read/write helpers remain private to their respective C
  owners.

The implementation is adapted from the byte-column discrimination approach
reviewed in `adesutherland/acph` at commit `c8b99aa`. CREXX does not link
that project or serialize its C structures.

## Common Header

Every payload is host-layout-independent and begins:

```text
u8  algorithm       1=linear, 2=openhash, 3=acph
u8  flags           zero in Release 1
u16 header_size
u32 key_length      fixed byte length, or zero for variable length
u32 case_count
```

All integers are little-endian. Offsets are absolute byte offsets from the
start of the payload. Targets are instruction addresses in the containing
module binary space. The enclosing `BINARY_CONST` logical length is the
payload length.

The opcode defines key interpretation: `jumpi` uses a signed eight-byte
little-endian integer; `jumps` exact UTF-8; `jumpr` trailing-space
canonical UTF-8; `jumpn` a canonical eight-byte IEEE-754 key; and
`jumpb`/`jumpbs` exact bytes. Numeric signed zero is folded. NaN source
values use an internal alias to the first case; `rxdas` omits that alias
because `rxas` recreates it. NaN case literals are rejected.

## Linear Body

The common header is followed by `case_count` 12-byte entries and then the
key blob:

```text
u32 key_offset
u32 key_length
u32 target
```

## Open-Hash Body

The 16-byte header adds a power-of-two `u32 slot_count`. Each immutable
16-byte slot contains:

```text
u32 fnv1a_hash
u32 key_offset       UINT32_MAX means empty
u32 key_length
u32 target
```

Tables are built at no more than 50% load. Lookup uses linear probing and an
exact length/byte comparison before returning a target.

## ACPH-Derived Body

The 16-byte header adds the root-node offset. Each node contains:

```text
u32 selected_column
u16 slot_count
u8  prime
u8  reserved
```

Each eight-byte node slot contains:

```text
u16 symbol           byte value, or 256 for end of key
u8  kind             0=empty, 1=leaf, 2=child
u8  reserved
u32 value_offset     leaf-record or child-node offset
```

A 12-byte leaf record contains key offset, key length, and target. Lookup
checks the selected symbol at every node and always performs a final exact key
comparison at a leaf.

## Validation And Corruption

`rxas` rejects duplicate canonical keys, inconsistent source modes,
variable/empty `jumpbs` widths, empty tables, unresolved procedure-local
symbols, and values outside packed widths.

The VM uses cheap bounds and structural checks while traversing:

- `jumpbs` raises trappable `OUT_OF_RANGE` when the table header declares a zero
  (variable-length) `key_length` or when `[offset, offset + key_length)` falls
  outside the source binary register's logical byte length.
- Ordinary `ACPH` misses—an empty slot (`kind == 0`), a non-matching selected
  column symbol (`stored_symbol <= 256 && stored_symbol != symbol`), or a final
  leaf length/byte mismatch—simply fall through to the next instruction.
- Invalid algorithms, malformed header sizes, invalid node `slot_count`/`prime`
  or `stored_symbol > 256`, unknown slot kinds, out-of-bounds node/key/leaf
  offsets, traversal exceeding `case_count` levels, or matched targets outside
  the module's `inst_size` raise `RXBIN_CORRUPTION`. Entry-local corruption that
  is never traversed need not be diagnosed eagerly.

Post-assembly mutation tests cover all three algorithms through product
`rxvm`. `rxdas` round-trip tests cover all six jump forms and re-execute
reconstructed modules through the product VM; the separate basic dispatch
contract covers both concrete execution engines where available.

## Algorithm Policy

Release 1 `auto` selection (`rx_jtable_select_auto` in
`binutils/include/rxjtable.h`) evaluates the final packed `case_count` and
`total_key_length`—including `jumpn`'s synthetic NaN alias entry when present:

| Packed shape | Algorithm |
| --- | --- |
| `case_count <= 1` | `linear` |
| `case_count >= 2` and mean key length `<= 2` bytes (`total_key_length <= 2 * case_count`, including fractional means) | `openhash` |
| `2..255` packed cases and mean key length `> 2` bytes | `acph` |
| `case_count >= 256` and mean key length `<= 4` bytes (`total_key_length <= 4 * case_count`, including fractional means) | `openhash` |
| `case_count >= 256` and mean key length `> 4` bytes | `acph` |

This chooses the packed lookup algorithm only. The compiler separately decides
whether a source ladder is profitable enough to become a table.
