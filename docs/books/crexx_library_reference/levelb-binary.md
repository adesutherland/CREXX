## Level B binary helpers

Import `rxfnsb` from `library.rxbin`. Positions for inspecting a value
start at **one**. Byte offsets for changing a buffer start at **zero**.

| Function | Result |
| --- | --- |
| `binlength(data)` | Number of bytes. |
| `binbyte(data, position)` | Byte value, or −1 outside the buffer. |
| `binsubstr(data, start, count)` | A copy of the selected bytes. Omit the count or use a negative count to take the rest. |
| `binpos(needle, data, start)` | First matching position at or after the optional start, or zero for no match or an empty needle. |
| `bincompare(a, b)` | First differing position, or zero for equal values. |
| `bin2x(data)` | Two uppercase hexadecimal digits per byte. |
| `x2bin(hex)` | Decoded bytes. Blanks are ignored and an odd digit count is padded on the left with zero. |

A nonpositive start for `binsubstr` or `binpos`, or an invalid hexadecimal
digit for `x2bin`, signals `INVALID_ARGUMENTS`.

### Changing a buffer

The first argument is a variable updated in place. Invalid spans, negative
lengths and byte values outside 0 through 255 signal `OUT_OF_RANGE`.

| Function | Effect |
| --- | --- |
| `binresize(data, length)` | Shorten the buffer or extend it with zeros. |
| `binclear(data)` | Set the length to zero. |
| `binfill(data, byte)` | Write one byte value throughout the current buffer. |
| `bincopy(dst, dst_offset, src, src_offset, length)` | Copy a span of bytes. |
| `binappend(dst, src)` | Append the entire source. |

### Migrating retired binary helpers

Check spans against the original length before changing a buffer. For a
zero-based offset `off` and length `n`, require `0 <= off <= size` and
`0 <= n <= size - off`. Make a copy first when the caller expects an
unchanged original.

| Retired helper | Replacement |
| --- | --- |
| `binconcat(a, b)` | Use the binary concatenation operator between the values, as in the example below. |
| `binsetbyte(data, pos, byte)` | Set `result = data`, then `<at..u8>(pos - 1) result = byte`. |
| `binoverlay(src, data, pos)` | Copy the target to `result`, then `call bincopy result, pos - 1, src, 0, binlength(src)`. |
| `bininsert(src, data, before)` | Clamp the one-based position to 1 through `binlength(data) + 1`, then join the prefix, inserted bytes and suffix. |
| `bindelstr(data, start, count)` | Join the prefix before `start` and the suffix after the removed span. A zero or omitted count deletes through the end. Require a positive start and nonnegative count. |
| `binupdate(dst, off, src)` | Use `call bincopy dst, off, src, 0, binlength(src)`. |
| `binfillat(data, off, n, byte)` | Resize a temporary buffer to `n`, fill it with `binfill`, then copy it to `off` with `bincopy`. |
| `binmemmove(data, dst, src, n)` | Save `part = binsubstr(data, src + 1, n)` before `call bincopy data, dst, part, 0, n`. This preserves overlapping bytes. |
| `binmakegap(data, off, n)` | Save the suffix at `off + 1`, resize to `off`, extend to `off + n`, then append the saved suffix. |
| `bindrop(data, off, n)` | Save the suffix at `off + n + 1`, resize to `off`, then append the saved suffix. |

```rexx
data = x2bin("00112233")
part = binsubstr(data, 1, 3)
call bincopy data, 1, part, 0, 3
say bin2x(data)                    /* 00001122 */
say bin2x(data || x2bin("FF"))     /* 00001122FF */
```

See the [packed buffer guide](../crexx_programming_guide/binary_memory.md)
for a complete gap insertion routine.
