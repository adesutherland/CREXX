## Level B Typed Numeric Procedures (`intabs.crexx`)

```rexx
intabs(number = .int) = .int
floatabs(number = .float) = .float
intsign(number = .int) = .int
floatsign(number = .float) = .int
intmin(first = .int, ... = .int) = .int
intmax(first = .int, ... = .int) = .int
floatmin(first = .float, ... = .float) = .float
floatmax(first = .float, ... = .float) = .float
```

`lib/rxfnsb/rexx/intabs.crexx` provides the `rxfnsb` library procedures for
native signed 64-bit `.int` and IEEE binary64 `.float` magnitude, sign, and
variadic minimum/maximum without `.decimal` conversion:

- `intabs(INT64_MIN)` signals `OVERFLOW_UNDERFLOW`.
- `floatabs(-0.0)` returns `0.0` and `NaN` propagates.
- `floatsign`, `floatmin`, and `floatmax` signal `INVALID_ARGUMENTS` on `NaN`.

For zero-import, compile-time polymorphic inline code across `.int`, `.float`,
and `.decimal` (including inside generic/macro templates and hot loops without
variadic call frames), use the explicit angle-bracket compiler intrinsics
`<abs>(x)`, `<sign>(x)`, `<min>(a, b, ...)`, and `<max>(a, b, ...)`; see
`docs/books/crexx_language_reference/operators.md`. Ordinary calls to `intabs`,
`intmin`, etc. always invoke `library.rxbin` (with non-variadic `intabs` /
`intsign` sealed as `RXI1` `.inline` capsules for `rxlink`).
