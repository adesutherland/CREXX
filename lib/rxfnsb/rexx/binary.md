## Level B binary helpers

`binary.crexx` is the typed Level B binary library. It exposes 12 essential
inspection, codec, and in-place buffer primitives:

- value-inspection helpers (`binlength`, `binbyte`, `binsubstr`, `binpos`,
  `bincompare`, `bin2x`, `x2bin`) use 1-based byte positions where positional;
- exposed packed-memory mutators (`binresize`, `binclear`, `binfill`,
  `bincopy`, `binappend`) use zero-based byte offsets matching `<at..type>` and
  RXAS binary-memory instructions;
- binary concatenation uses native `||` (`left || right`), and single-byte
  writes use `<at..u8>(offset) buf = byte`.

## Binary value helpers

| Function | Result | Contract |
| --- | --- | --- |
| `binlength(data = .binary)` | `.int` | Logical byte length. |
| `binbyte(data = .binary, position = .int)` | `.int` | Byte at a 1-based position, or `-1` outside the value. |
| `binsubstr(data = .binary, start = .int, count = -1)` | `.binary` | Copied slice; a negative count means through the end. |
| `binpos(needle = .binary, haystack = .binary, start = 1)` | `.int` | First 1-based match or zero; an empty needle returns zero. |
| `bincompare(left = .binary, right = .binary)` | `.int` | Zero when equal, otherwise the first differing 1-based position. |
| `bin2x(data = .binary)` | `.string` | Two uppercase hexadecimal digits per byte (`O(N)` pre-sized buffer). |
| `x2bin(hex = .string)` | `.binary` | Decode hex, ignoring ASCII blanks and left-padding an odd nibble (`O(N)` pre-sized buffer). |

`binsubstr` and `binpos` raise `INVALID_ARGUMENTS` for a nonpositive 1-based
start, and `x2bin` raises it for any non-blank character that is not
hexadecimal.

## Packed-memory mutators

The first argument of each mutator is declared with `arg expose`, so the
caller's binary variable changes in place.

| Function | Effect |
| --- | --- |
| `binresize(data, length)` | Preserve or zero-grow to `length`. |
| `binclear(data)` | Set the logical length to zero. |
| `binfill(data, byte)` | Fill every current byte. |
| `bincopy(dst, dst_offset, src, src_offset, length)` | Copy between binary values. |
| `binappend(dst, src)` | Append every source byte. |

Invalid spans, negative lengths, and bytes outside `0..255` raise
`OUT_OF_RANGE`.

The focused harness is `lib/rxfnsb/tests_functional/ts_binary.crexx`.
