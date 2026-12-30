## Migrating from `index`

Replace `index(text, needle, start)` with `pos(needle, text, start)`.
**Swap the first two arguments.** The optional start and the result count
characters from one. For example, `pos("b", "abc")` returns `2`.
An unsuccessful search returns zero.
