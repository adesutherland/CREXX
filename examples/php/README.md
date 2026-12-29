# Phase 1 PHP-to-cREXX converter

This example is the first source-to-source migration slice described in
[`design-php.md`](design-php.md). The Level L grammar defines the supported PHP
syntax; [`php_reader.crexx`](php_reader.crexx) walks the generated parse tree
and writes readable cREXX source.

[`migration.php`](migration.php) exercises scalar variables, arithmetic,
string concatenation, `echo`, `if/else`, and `while`.

[`php-array-sample.php`](php-array-sample.php) exercises list and associative
arrays, lookup, `count()`, and insertion-order `foreach`.

[`php-functions-sample.php`](php-functions-sample.php) exercises user-defined
functions and scalar returns. [`php-string-sample.php`](php-string-sample.php)
exercises the first built-in string-function compatibility slice.

[`php-numeric-sample.php`](php-numeric-sample.php) exercises the first numeric
function compatibility slice.

## Build and run

With the cREXX SDK's `bin` directory on `PATH`, run the graph from the repository
root. The default runs the functions and string samples.

```sh
crexx examples/php/setup.graph.build
```

To run all four samples, including numeric and migration, select the last
target in the chain.

```sh
rxbuild examples/php/setup.graph.build run-php-migration
```

The graph builds the grammar, array runtime and reader before translating
the selected samples. Products go under `.crexx-build/php-graph/`.
The reader replaces its generated sources on each conversion. The array
migration sample is separate from the four graph inputs.

The sample lines show `expected=... result=...` for inspection. Those labels
are not runtime assertions: successful execution alone does not check the
values. The maintained grouping control separately checks parenthesized reader
output against an independent tree.

## Embedded source example

## Supported functions

The current reader supports the following function forms:

- User-defined scalar functions with parameters, `return` expressions, and
  calls used inside expressions.
- String functions: `strlen`, `strtoupper`, `strtolower`, `trim`, `ltrim`,
  `rtrim`, `strrev`, `substr`, `strpos`, and string-only `str_replace`.
- Numeric functions: `abs`, `min`, `max`, `intval`, `floatval`, `round`,
  `ceil`, and `floor`.

String and numeric built-ins currently accept scalar arguments. PHP-specific
conversion details for arrays, booleans, `null`, invalid numeric strings,
negative substring offsets, and array-based replacement/search are not yet
implemented. The supported surface and deferred cases are maintained in
[`design-php.md`](design-php.md).

[`php_embedded.rxpp`](php_embedded.rxpp) demonstrates keeping a PHP example
visible inside an RXPP member. `##DALIAS PHP` collects the `PHP ... END PHP`
block into an array and calls `exec_to_process`. The sample callback only
exports the collected text to `php_embedded_source.php`; it deliberately does
not launch a nested VM or choose a PHP reader. A separate PHP conversion
service will own that process boundary.

Run the RXPP sample normally; it only demonstrates collection and export:

```powershell
crexx.exe examples/php/php_embedded.rxpp
```

To convert that exported source, use it as a `COMPILE APPLICATION` input with
the grammar/reader phases shown in `setup.graph.build`. No `php_convert` executable
is supplied by this example.

## Current limits

This is a procedural subset translator, not a PHP implementation. `echo` uses
line-oriented `say`; translated variable names follow cREXX case-insensitive
binding. Runtime scalar values and function arguments use the documented
typed/text conversion subset. PHP references, copy-on-write compatibility,
complete key conversion, exact warnings and the full built-in library are not
provided. The design documents distinguish these limits from later extensions.

Phase 1 note: initialize a variable before an `if` or `while` block when the
variable is assigned inside that block and used afterward. This keeps the
generated cREXX binding in the outer scope; `php-sample-1.php` demonstrates
this with `$discount`.
