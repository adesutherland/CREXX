## Migrating from `filter`

To drop all characters in a set, test each Unicode character with `pos`.
An empty removal set keeps the whole input.

```rexx
text = "apricot"
remove = "ai"
kept = ""
do i = 1 to length(text)
  ch = substr(text, i, 1)
  if pos(ch, remove) = 0 then kept = kept || ch
end
say kept  /* prcot */
```
