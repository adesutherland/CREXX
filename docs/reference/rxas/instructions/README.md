# RXAS Instruction Sections

These files group the `RXAS 1.0` (`RXBIN 008`) source-accepted mnemonics by
functional family for human reading rather than numeric opcode order. See the
[reference overview](../README.md) and [instruction inventory](../instruction-inventory.md)
for the complete 1-to-1 index against `rxas -i`.

## Human Reference Format

Instruction pages use a stable Markdown shape so they can be read by people and
processed by documentation tooling:

1. Keep one second-level heading per mnemonic: ``## `mnemonic` ``.
2. Begin with one short paragraph that says what the instruction is for.
3. Use a `### Forms` table for opcode, syntax, and effect.
4. Use `### Operands`, `### Operands And Semantics`, `### Semantics`,
   `### Signals`, `### Example`, and `### Related` when those sections add
   useful detail.
5. Keep assembler syntax examples in fenced code blocks whose language is
   exactly `rxas`. Put test metadata in the preceding HTML comment, not in the
   fence info string, so syntax highlighters only need to recognise `rxas`.

Example block convention:

<!-- rxas-example name="example-name" test="run" -->
```rxas
.globals=0

main() .locals=1
    ret
```

Optional expected output should immediately follow the source block:

<!-- rxas-output for="example-name" -->
```text
expected output
```

Use `test="assemble"` for examples that should only be assembled, and
`test="run"` for examples that should be assembled and executed. A testable
example must be a complete RXAS source file unless the surrounding text
explicitly marks it as a fragment.

| Section | Mnemonics | File |
| --- | ---: | --- |
| Program Control And Calls | 29 | [01-program-control.md](01-program-control.md) |
| Data Movement And Conversion | 7 | [02-data-movement-and-conversion.md](02-data-movement-and-conversion.md) |
| Integer, Logical, And Boolean | 47 | [03-integer-logical-and-boolean.md](03-integer-logical-and-boolean.md) |
| Floating Point | 20 | [04-floating-point.md](04-floating-point.md) |
| Decimal And Numeric Settings | 38 | [05-decimal-and-numeric-settings.md](05-decimal-and-numeric-settings.md) |
| Strings And Characters | 34 | [06-strings-and-characters.md](06-strings-and-characters.md) |
| Binary Memory | 44 | [07-binary-memory.md](07-binary-memory.md) |
| Arrays, Attributes, References, And Objects | 39 | [08-arrays-attributes-references-and-objects.md](08-arrays-attributes-references-and-objects.md) |
| I/O, Sockets, Processes, And Time | 46 | [09-io-sockets-processes-and-time.md](09-io-sockets-processes-and-time.md) |
| Signals, Breakpoints, And Runtime | 17 | [10-signals-breakpoints-and-runtime.md](10-signals-breakpoints-and-runtime.md) |
| Metadata And Introspection | 12 | [11-metadata-and-introspection.md](11-metadata-and-introspection.md) |
| Uncategorized Review | 0 | [99-uncategorized-review.md](99-uncategorized-review.md) |
