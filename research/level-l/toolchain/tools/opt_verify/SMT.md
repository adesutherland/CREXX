# RXAS SMT oracle

`rxas_smt.rexx` compares two handwritten RXAS fragments in the same procedure.
It emits SMT-LIB2 and invokes Z3 or cvc5 through `ADDRESS CREXX`. The standalone
Level B program imports only `rxfnsb`.

```text
rxas_smt --before before.rxas --after after.rxas --live-out r0.int,r1.flags --solver z3
```

| Exit | Verdict | Meaning |
| --- | --- | --- |
| 0 | `PROVED EQUIVALENT` | Every admitted entry state is safe from the unmodelled hazards below and both fragments have the same observed outcomes. |
| 1 | `COUNTEREXAMPLE` | The verifier found a concrete input that distinguishes the outcomes. |
| 2 | `UNKNOWN` | The verifier refused the fragment, found a possible unmodelled hazard, could only distinguish abstract states, or could not obtain a decisive solver result. |

A bare `rN` selects its integer component, as in earlier versions.
`rN.int`, `rN.flags`, `rN.float` and `rN.string` select an integer, the
32-bit status word, the exact binary64 bits and the string respectively. Omit
`--live-out` to select the integer components of the referenced registers.
A proof always distinguishes an explicit operand-free `ret`, fallthrough and
a named terminal exit. Active bindings matter because a later write through
one register can change the value seen through another.

The solver must be on `PATH`. Without `--solver`, the oracle tries Z3 then
cvc5. Each solver process has ten seconds. The public launcher gives the
whole CLI fourteen seconds inside a fifteen-second invocation budget.
`--smt2 FILE` saves the safety and equivalence queries for replay. The CLI
separately asks for concrete inputs when the equivalence query finds a
difference. A parse refusal preserves an existing file.

## Entry and instruction contracts

Supply instruction bodies with matching local storage and external bindings.
Locals initially have distinct base cells. The caller establishes register
bounds, valid UTF-8 string components on a UTF-8 VM, sufficient memory, and
the absence of external aliases, native owners, reference descriptors and
observable retirement. The boundary excludes local signal handlers,
asynchronous observations, executable
TRACE/debug hooks and physical layout or instruction counting. Remove directives,
metadata and procedure headers only after checking their duties separately.

String literals use double quotes and unescaped Unicode scalar values through
U+2FFFF, the SMT string alphabet. Float literals accept a signed or unsigned
decimal significand with a point and up to 32 digits. Other literal forms
return `UNKNOWN`. Entry float components may have any binary64 bit pattern.

| Operation | Admitted observation |
| --- | --- |
| Integer operations | Integer-literal `load`, `icopy`, `inc`, `dec`, `inot`, `itob`, `btoi`, arithmetic, bitwise operations, shifts, integer comparisons and Boolean operations. The formulas distinguish signed and unsigned operations and preserve zero/nonzero branch behaviour. |
| Status | `setflags rN,mask` follows `rxflags_public_write`. Each requested nonempty compiler-ABI, language, library or user band replaces that band. An empty band retains its old bits when another public band is requested. With no public bits requested, only VM-private and language bits survive. `brflags` tests whether any selected readable bit is set. |
| Strings and floats | `scopy` copies a string, `concat` joins its operands directly, and `sconcat` inserts one ASCII space. In the UTF-8 profile `strlen` counts code points. Float transport observes bit patterns, including signed zero. |
| Bindings and attributes | `link dst,src` selects the source's current cell. `unlink dst` restores the destination's base cell. `getattrs dst,obj` reads the logical child count. `attrlink dst,obj,index` binds the destination to a child. `attrgeti/f/s dst,index,obj` reads the indicated component into the destination. |
| Whole value | `copy` transfers the source value, including its status and logical attributes. `null` resets the integer, float, string and child count. The UTF-8 VM marks the empty string with its four normalization certificates. |
| Control | Forward `br`, `brt`, `brf`, `igtbr`, `iltbr`, `brflags`, `nop` and operand-free `ret`. Labels occupy their own line. Nested block comments and RXAS `*` comments are accepted. |

The two flags operands in `setflags r2,65536` followed by `setflags r2,16777216`
select different bands. Both bits survive. A later integer load cannot justify
folding a flag branch on the assumption that the entire status word became
zero. For component writers, the verifier preserves unaffected bits and can
represent an unspecified transfer with a shared uninterpreted function.
For example, integer setters on owner-free cells preserve the public bands.
String-component transport can copy UTF-8 and normalization status. A
`strlen` that validates its input can refresh the source's cached status.
The native flag partition and instruction contracts are maintained in
[rxflags.h](../../../../../binutils/include/rxflags.h) and the
[RXAS data-movement reference](../../../../../docs/reference/rxas/instructions/02-data-movement-and-conversion.md).

Register-to-register `load`, `move`, attribute setters, reference creation,
reference links and expiry, float/decimal arithmetic, local `sigbr`/`sigcatch`,
loops and backedges are outside the component model. A register number names
a binding; reads and writes follow its current cell, including through a
forward branch join.

## Terminal exits and safety

Attribute indices are **one-based**. When the index is below one or above the
object's logical child count, both `attrlink` and `attrget*` terminate with
`OUT_OF_RANGE` before rebinding or writing. Equality compares the predicate
for reaching that named exit. A terminal path has no live-out component or
binding observations, and no later instruction executes.
This permits proving two equally checked accesses and can expose a rewrite
that drops the check or changes its index. See the
[attribute instruction contract](../../../../../docs/reference/rxas/instructions/08-arrays-attributes-references-and-objects.md).

The verifier first asks whether either fragment can reach an unmodelled
hazard. A reachable signed overflow, division by zero,
`MIN_INT64 / -1`, out-of-range shift or host-dependent signed shift yields
`UNKNOWN`, even for an identical pair. The verifier compares live components,
bindings and exits only after this safety query is unsatisfiable. A reach
predicate guards each instruction and write across the forward control flow.
For `concat` and `sconcat` the verifier bounds the UTF-8 byte length using
four bytes per code point. If the combined length could exceed the VM's
32-bit string metric under that bound, the result is `UNKNOWN`.

A register binds to a base cell or a one-based child path. A child write
updates the value at its ancestors. Whole-value `copy` gives the destination
its own children when either copy is later mutated. The oracle admits paths
up to eight attribute links deep and refuses a possible whole-value overwrite
that would invalidate a surviving child binding.

An abstract difference alone can arise from an unspecified flag transfer.
For a component counterexample the solver must also find concrete entry
values using the UTF-8 VM transfers. This second query uses roots with at
most two leaf children and valid cached strings drawn from `""`, `"a"`
and `"ab"`. The witness includes the integer, flags, float bits, string and
child count. A difference outside that family can yield `UNKNOWN`. The
universal proof uses the full admitted entry domain.

## Opaque suffixes

The existing conservative mode transports a complete uninterpreted `State`
for conversions and ordinary, uncounted calls. Congruent operations on equal
incoming states have equal results, continuation decisions and effects.
Distinct integer-component writes and full setters retain separate state
transfers. With a component prefix, identical guarded instruction transitions
can be carried through an opaque suffix. A difference that the full-state
model cannot resolve yields `UNKNOWN`. A counted call, an unsafe
float-to-integer conversion, or a scalar instruction that would depend on
unmodelled effects after an opaque operation is refused. Register
`scopy`, `fcopy` and `copy` following an opaque call continue on its
success path through the same full-state model.

## Calibration C

The lightweight calibration consists only of two Z3 comparisons against the
same three-line input, under the integer-component entry assumptions above:

```text
rxas_smt --before smt-fixtures/calibration-before.rxas --after smt-fixtures/calibration-valid.rxas --live-out r0 --solver z3
rxas_smt --before smt-fixtures/calibration-before.rxas --after smt-fixtures/calibration-invalid.rxas --live-out r0 --solver z3
```

The valid target replaces addition of zero with NOP and must return
`PROVED EQUIVALENT` (0). The deliberately invalid target complements the copied
integer and must return `COUNTEREXAMPLE` (1) with concrete inputs. Each invocation
has the same whole-process cap. This does not run the larger admission panel.

## Component controls

Run the [component panel](run_smt_components.cmake) with the existing Release
tools and a private scratch directory. An optional `-DSMT_IMAGE=<path>` reuses
an already compiled verifier. The [PoC-3 runner](../rxi1_poc/run_poc3.cmake)
accepts `-DPOC3_SMT_ONLY=ON` for the handwritten splice witnesses.
Both runners check the verdict and exit code for each comparison.

```sh
cmake -DBUILD_DIR=/path/to/cmake-build-release -DSCRATCH_DIR=/path/to/private-scratch -P run_smt_components.cmake
```

## Maintained independent controls

All pairs below use `--live-out r0` except the opaque pairs, which use `r0,r2`.
These files are independently handwritten inputs/targets, not captured output.

| Before | After | Expected |
| --- | --- | --- |
| `smt-fixtures/identity-before.rxas` | `identity-after.rxas` | Proved: multiply by one is integer component COPY. |
| `smt-fixtures/xor-before.rxas` | `xor-after.rxas` | Proved: XOR-self is zero. |
| `smt-fixtures/xor-before.rxas` | `wrong-after.rxas` | Concrete counterexample: deliberate zero-to-one fault. |
| `smt-fixtures/diamond-before.rxas` | `diamond-after.rxas` | Proved: both guarded arms produce 42. |
| `smt-fixtures/comments-before.rxas` | `diamond-after.rxas` | Proved: nested/star comments and case-insensitive symbols follow RXAS. |
| `smt-fixtures/invalid-slash-comment.rxas` | itself | Unknown: invalid slash-line comment is not ignored. |
| `smt-fixtures/opaque-before.rxas` | `opaque-after.rxas` | Proved: equal full-state construction and unchanged conversion/call suffix. |
| `smt-fixtures/opaque-before.rxas` | `opaque-different.rxas` | Unknown: different opaque procedure transition. |
| `smt-fixtures/overflow.rxas` | itself | Unknown: reachable signed overflow for some input. |
| `smt-fixtures/undefined-shift.rxas` | itself | Unknown: invalid shift count. |
| `smt-fixtures/cycle.rxas` | itself | Unknown: backedge. |
| `smt-fixtures/alias-load.rxas` | itself | Unknown: register binding is not scalar COPY. |
| `smt-fixtures/return.rxas` | `fallthrough.rxas` | Counterexample: return and fallthrough are different exits. |
| `smt-fixtures/setter-before.rxas` | `setter-after.rxas` | Unknown: different full-state setter classes before an opaque call. |

Hard resource limits are 4,096 instructions per fragment, 8,192 physical lines,
4,096 characters per line, 1,048,576 characters per source and 2,048 distinct
input registers across both fragments. Limits cause `UNKNOWN`, never proof.
This is a bounded independent diagnostic oracle, not release, performance,
full-program or sanitizer qualification.

The owning semantics are the repository's RXAS instruction reference, especially
[integer operations](../../../../../docs/reference/rxas/instructions/03-integer-logical-and-boolean.md),
[data movement](../../../../../docs/reference/rxas/instructions/02-data-movement-and-conversion.md)
and [program control](../../../../../docs/reference/rxas/instructions/01-program-control.md).
