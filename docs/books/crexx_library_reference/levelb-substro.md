## Migrating from `substro`

Change the name to `substr` and keep the arguments in order. Omitting
the length selects the remaining characters. Giving a length requests an
exact width. For example, `substr("abc", 2)` yields `"bc"` and
`substr("abc", 2, 4, ".")` yields `"bc.."`.
