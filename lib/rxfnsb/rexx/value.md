## Level B `value`

`value(name)` is a Level B caller-frame introspection helper. It is distinct
from the assigning Classic `VALUE` built-in function.

```rexx
value(name = .string) = .string
```

The helper searches the immediate caller procedure's source metadata for a
visible scalar register or constant. Names are matched case-insensitively and
exactly. Integers, floats, decimals and booleans use their normal string
conversion. For example, a true boolean returns `"1"`. Strings are returned
unchanged.

- An empty name returns an empty string.
- A name that is absent, cleared, or outside the immediate caller procedure
  returns its uppercase spelling.
- The helper is read-only and does not create or assign a variable.
- Arrays, objects, stems, and compound Classic variables are outside this
  Level B helper's contract.

The metadata scan stops at the caller's `.meta_func` boundary. This is required
because `linkparent` can safely read only a register number belonging to the
immediate parent frame.

## Examples

With `-n`, the compiler must describe the visible scalar bindings at the
call site. Optimised Level B uses the locations and constants that can
still be identified reliably. A numeric constant can retain its source
spelling, such as `42.50`, where a register would print `42.5`.
If a binding disappears, `value` returns
the uppercase name, such as `"COUNT"`. Pass the value explicitly when a
program depends on it. This example assumes an unoptimised caller.

```rexx
count = 12
say value("count")    /* 12 */
say value("missing")  /* MISSING */
say value("")         /* empty string */
```

The focused test `lib/rxfnsb/tests_functional/ts_value.crexx` covers integer,
float, decimal, boolean, string, constant, blank, empty, missing, exact-name,
visibility and procedure-boundary behaviour.

## Level B `symbol`

`symbol(name)` classifies a candidate against the compiled Level B source scope
at the call site.

With `-n`, a visible local must be reported as `VAR`. In optimised Level B,
an eliminated binding can have no record and then gives `LIT`. A record
must never refer to a shadowed variable or a reused register. This
example assumes an unoptimised caller.

```rexx
count = 3
say symbol("count")  /* VAR */
say symbol("unused") /* LIT */
say symbol("a*b")    /* BAD */
```

The `.string` result is:

- `BAD` when the text is empty, contains a character outside ASCII letters,
  digits, underscore, and period, or is a Level B reserved word;
- `VAR` when current caller metadata identifies the name as a visible variable
  or constant binding;
- `LIT` when the name is valid but has no visible binding.

`lib/rxfnsb/tests_functional/ts_symbol.crexx` covers visible integer/string
variables, literal values, unused names, exact reserved-word matching, dotted
constants, underscore names, empty text, and invalid characters.
