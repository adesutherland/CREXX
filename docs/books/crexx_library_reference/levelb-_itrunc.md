## Migrating from `_itrunc`

The private helper has been removed. For numeric truncation to an integer
string use `floattrunc(x, 0)` for a float or `trunc(x, 0)` for a decimal.
To keep the sign of a formatted value such as `"-0.125"`, take the text
before the decimal point, or the whole text if no point is present.
