## Migrating from `find`

Use `wordpos(needle, text, start)` with the same arguments. The optional
start counts words from one. The result is a word number, or zero for no
match. For example, `wordpos("red fox", "a red fox")` returns `2`.
