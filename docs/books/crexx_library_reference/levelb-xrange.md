## Migrating from `xrange`

Use the `.rexx` method in `classlib.rxbin` with the initial character as
the receiver and the final character as the argument.

```rexx
import rexx
say .rexx("a").xrange("f").toString()  /* abcdef */
```

Each endpoint must be one character in U+0000 through U+00FF or the
method signals `INVALID_ARGUMENTS`. The range includes both endpoints
and wraps at U+00FF. Use `sequence` for a non-wrapping Unicode range.
[Classic Level C XRANGE](../../../lib/rxfnsc/xrange.md) is unchanged.
