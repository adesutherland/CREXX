# Level B built-in functions

## Migrating to the Release 1 library

Recompile callers against the matching libraries. The smaller `library.rxbin`
still supplies `rxfnsb` and `rxjson`. For the following functions, make the
named package available both at compile time and when running the program.

| Previous use | Change to make |
| --- | --- |
| Socket calls | Keep `import rxsocket` and add `rxfnsg.rxbin`. |
| Regular expressions | Keep `import rxregex` and add `rxfnsg.rxbin`. Read match positions with `regexdetails()`. The internal `rxlite_*` state is private. |
| `qextractall`, `qextractpair`, `qremoveall`, `qsplitsafe`, `qsubword`, `qwordindex`, `qwordlength`, `qwordpos` | Add `import rxfnsg` and `rxfnsg.rxbin`. Keep `import rxfnsb` for the other quote-aware operations. |
| `fmtmask`, `compilemask`, `runmask` | Use `import rxfnsg` and `fmtmask(mask, ...)` from `rxfnsg.rxbin`. There is no public token-array interface. |
| `fsayfmt` | Import `rxcpexits` from the FSAY exit package. |
| `reradix`, `xrange` | Import `rexx` from `classlib.rxbin` and use the methods described below. |

The aliases `find`, `index` and `substro` have been retired. Use `wordpos`,
`pos` (needle first) and `substr`. See the individual entries for examples,
including how to replace `filter`, `splice` and the retired binary helpers.

For `afterword(text, n)`, require a positive word number. Set
`p = wordindex(text, n)`. Return the empty string if `p = 0`, otherwise
return `substr(text, p + wordlength(text, n))` to keep all following spaces.

The `wordrep` routine is local to `examples/xref.crexx`. For an existing word,
replace the span given by `wordindex` and `wordlength` as shown under
`splice`. Use `space` afterwards if you want normalised spacing.
