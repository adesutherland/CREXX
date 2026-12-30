## Migrating from `_ftrunc`

The private helper has been removed. For a fixed-point string use
`p = pos(".", text)`. Take `substr(text, p + 1)` if `p > 0`, otherwise
use the empty string. For numeric truncation to a chosen number of places
use `floattrunc(x, places)` for a float or `trunc(x, places)` for a decimal.
