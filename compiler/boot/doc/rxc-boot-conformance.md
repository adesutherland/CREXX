# `rxc-boot` conformance and Level B parity contract

<a id="rxc-boot-conformance"></a>

`rxc-boot` implements the locked-down Release 1 **Level B** language surface
(`CC-AC-02`, `CC-AC-11`) required to seed the entire cREXX standard library and
Level L compiler/assembler toolchain, while enforcing the same negative dialect
boundaries as `rxc-b`.

---

## 1. Exact semantic parity with `rxc-b` (`CC-AC-11`)

On valid Level B programs, `rxc-boot` agrees with `rxc-b` on observable runtime
values, signals, call ABI, and RXBIN 009 metadata contracts:

- **Types, 1-D arrays & OOP:** `.void`, `.boolean`, `.int`, `.float`, `.decimal`,
  `.string`, `.binary`, `.object`, nominal classes, interfaces (`implements`),
  `*: factory` and named factories, `: match` constructors, 1-D bounded and
  unbounded arrays (`.T[]`, `.T[*]`, `.T[N]`, `.T[L to H]`, `.T[L to *]`), in-place
  1-D `CLEAR arr` (`setattrs`), `reference .T` / `dereference` / `snapshot`, and
  `with register.N[.view]` / `register.N.flags.*` views.
- **Numeric & logical semantics (`llscalar` parity):** `.decimal` > `.float` >
  `.int` promotion (`5 / 2 = 2` under `numeric_common`, `'2' / 3` -> `.float`),
  IEEE `-0.0` unary negation, short-circuit `&` / `|` without `expose`-argument
  register aliasing, `<and>`, `<or>`, `<xor>`, `<not>`, `<shl>`, `<shr>`,
  `<ushr>` (`iushr`), `<has>` (`ine(iand(a, b), 0)`), `<set>`, `<clear>`,
  `<idiv>`, `<mod>`, `<rem>`, and mid-body `NUMERIC`.
- **Unified `<xxx>` intrinsic vs library boundary:** Polymorphic `<min>`,
  `<max>`, `<abs>`, `<sign>`, `<blen>`, `<typeof>`, `<initialized>`,
  `<refvalid>`, `<sizeof..*>`, `<at..*>`, `<packed..*>`, and
  `<compare..binary>` compile directly to VM instructions with zero library
  imports, whereas ordinary `foo(...)` calls always bind to `library.rxbin` or
  user procedures with zero hidden compiler overrides.
- **Bootstrap `PARSE` (`0x5001` `PARSEPLAN` v1):** `PARSE [UPPER|LOWER] VAR sym`
  and `PARSE [UPPER|LOWER] VALUE expr WITH template` with target variables, `.`
  drops, whitespace word splitting, quoted literal delimiters, and integer
  column positions (`n`, `=n`, `+n`, `-n`).
- **Control flow, signals & `ADDRESS`:** Counted-`DO` lexical scope isolation,
  `DO LABEL name ... END [name]` (`LEAVE name` / `ITERATE name`), `SELECT`
  (`SELECT CASE` trap refusal), `DO ... ON SIGNAL` (`ITERATE` / `LEAVE` /
  `RETURN` `sigpop` unwind), `SIGNAL OFF` root-default restoration, `ADDRESS`
  environment selection vs command dispatch (including concatenated literals,
  `:var`, `:arr[]`, `:stem.`, `EXPOSE`, `SANDBOX`), and catalogue-checked inline
  `ASSEMBLER`.

---

## 2. Permissive UTF-8 lexical rule (`CC-AC-02`)

To avoid bundling Unicode 17.0.0 UAX #31 property tables in the C99 Stage-0
seed:

- `rxc-boot` validates that the entire source buffer is well-formed UTF-8
  (rejecting overlong encodings, surrogates, and truncated sequences).
- Keywords and ASCII identifiers use 7-bit ASCII case folding, while non-ASCII
  UTF-8 bytes (`>= 0x80`, including `¬` `U+00AC` negation and UTF-8 identifiers,
  string literals, and comments) pass through cleanly.
- Strict Unicode 17.0.0 `XID_Start` / `XID_Continue` identifier class validation
  is enforced by the promoted pure-Rexx compilers (`rxc-b` and `rxc-g`) generated
  from `levelb.rxl` and `levelg.rxl`.

---

## 3. Intentional exclusions in `rxc-boot`

1. **Level G and Classic Level C constructs fail closed:** Multi-dimensional
   arrays, `APPEND`/`INSERT`/`REMOVE`, `<eq>`, dynamic/ambient `PARSE` (`ARG`,
   `PULL`, `SOURCE`, `VERSION`, `INTO`, `TRIM`, `(expr)`), `PUSH`/`QUEUE`/`PULL`,
   `TRACE`, `: task` / `DO PARALLEL`, `INTERPRET`, and user compiler exits are
   rejected with located diagnostics.
2. **CLI project-cache & diagnostic-catalog flags:** `--project-dependencies`,
   `--check-project-dependencies`, `--import-resolution-report`, and localized
   warning catalogs belong to the production pure-Rexx CLI (`llprojectcli`) in
   `rxc`, `rxc-b`, and `rxc-g`.
3. **Maintained regression suites:** `rxc_boot_regressions`, `rxc_boot_address`,
   `check_bootstrap_build`, and `bg_shared_contracts` (`verify_four_way_positive`
   and `verify_three_way_negative`) verify `rxc-boot` parity continuously.
