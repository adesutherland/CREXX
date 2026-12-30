## Migrating from `splice`

For `splice(replacement, text, at, count)`, join the prefix, replacement
and suffix. Clamp the insertion point and removal length before slicing.
This avoids padding when the position is beyond the end.

```rexx
text = "abcdef"
replacement = "X"
at = 3
count = 2
if at < 1 | count < 0 then
  assembler signal "INVALID_ARGUMENTS", "invalid splice"
prefix = <min>(at - 1, length(text))
skip = <min>(count, length(text) - prefix)
say left(text, prefix) || replacement || substr(text, prefix + skip + 1)
                             /* abXef */
```

A count of zero inserts without deleting. An empty replacement deletes
the selected characters. Positions count Unicode characters.
