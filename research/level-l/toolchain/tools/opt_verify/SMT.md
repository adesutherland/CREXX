# RXAS SMT oracle

`rxas_smt.rexx` is an independent Level B diagnostic program. It emits an
SMT-LIB2 `QF_UFBV` script to stdout and invokes an external `z3` or `cvc5`
through `ADDRESS CREXX "run :launch[]"`. It has no Python runtime dependency.
The solver must already be on `PATH`; `--solver z3|cvc5` selects one, otherwise
Z3 is tried before cvc5. Each solver process retains its ten-second solver
limit. The public launcher additionally encloses the complete CLI, including
all safety, equality, model and concrete-value requests, in a 14-second child
budget, reserving one second for launch/report/cleanup within the hard
15-second whole-invocation cap. Timeout returns `UNKNOWN` (exit 2); there is no
proof from an incomplete request.

```text
rxas_smt --before before.rxas --after after.rxas [--live-out r0,r1] [--solver z3|cvc5] [--smt2 FILE]
```

Use the repository's ordinary Level B compile/assemble/link launcher. The only
import is `rxfnsb`. The oracle does not run an optimizer or change its behavior.
`--smt2 FILE` additionally writes both queries to a chosen artifact before
solver execution. It exclusively creates a sibling temporary file, checks
flush/error/close, then renames it into place. Refused parsing leaves an existing
artifact unchanged; failed publication removes the owned temporary file and
returns `UNKNOWN`. Solver I/O stays in memory and creates no temporary files.
Verdicts are SMT comments, so captured stdout remains an executable SMT2 script:

| Exit | Verdict | Meaning |
| --- | --- | --- |
| 0 | `PROVED EQUIVALENT` | Safety and equivalence queries are both `unsat` within the admission contract below. |
| 1 | `COUNTEREXAMPLE` | A scalar-only miter is `sat`, with concrete 64-bit input register values. |
| 2 | `UNKNOWN` | Unsupported/invalid fragment, possible signal or undefined behavior, abstract opaque difference, missing/failed/timed-out solver, or unusable model. |

The default observations are the union of referenced local integer registers;
`--live-out` supplies an explicit nonempty projection. Unobserved scalar writes
may differ. Explicit return and normal boundary fallthrough are also observed
as separate guarded exit predicates. For an equivalence `sat`, the oracle explicitly requests `(get-model)` and
requires a complete model response. Scalar cases then separately request
`(get-value ...)` for concrete extraction. The diagnostic model is printed as
SMT comments; each request solves the same miter independently. A counterexample
lists every declared input as an exact SMT bit
pattern (`#x...`, `#b...`, or `(_ bvN 64)`), including old destination values.
These are concrete signed-64 representations; they can be used to initialize a
separate handwritten RXAS replay. `sat` from an uninterpreted opaque abstraction
is **not** labelled a concrete counterexample.

## Admission contract

Inputs are instruction fragments from the same ambient procedure, with matching
register storage and external bindings. They are not complete modules. Remove
procedure headers, directives and metadata only when a separate review has
established the fragment boundary. This oracle does not validate those removed
parts or prove their irrelevance.

At entry, every scalar register read has a valid 64-bit integer component. Local
registers name distinct storage, without reference aliases, native owners or
retirement duties. The scalar proof observes the integer projection. Direct
component writes preserve hidden state, while LOAD and REG_RETURN_INT-based setters can
have reference/native retirement effects outside that projection. The entry
exclusions keep those duties absent during a scalar-only fragment; opaque
suffixes retain the distinct setter effects through semantic State. The result
therefore proves the specified integer projection, **not whole VALUE
equivalence**, status-bit equality, alias safety, or destination retirement. In particular, register `load`, `swap`, `endlife`,
reference operations, flags, numeric settings, signals, TRACE and frame operations
are refused. Valid storage/register bounds belong to the caller's boundary
review; register IDs remain sparse and do not determine array allocation size.

No asynchronous handler, local branch handler, executable TRACE/debug hook,
physical-layout/PC observation, instruction-accounting observation or externally
timed interruption may observe the fragment. A plain operand-free `ret` ends a
path at the boundary with an explicit return exit, distinguished from normal
fallthrough. This does not model returning a VALUE or destroying a frame.
Same-line labels, loops/backedges, multiple procedures and unknown instructions
are refused. Labels must occupy their own line. Nested block comments and
RXAS `*` line comments are accepted; `//` is not RXAS comment syntax. Decimal
integer literals are checked lexically against the signed 64-bit range before SMT emission.

Supported scalar instructions are:

- Integer-literal `load`, register `icopy`, `inc`, `dec`, `inot`, `itob`, `btoi`.
- `iadd`, `isub`, `imult`, `idiv`, `imod`, `iand`, `ior`, `ixor`, `ishl`, `ishr`.
- `ieq`, `ine`, `igt`, `igte`, `ilt`, `ilte`, integer Boolean `and`, `or`, `not`.
- Forward `br`, `brt`, `brf`, `igtbr`, `iltbr`, `nop`, operand-free `ret`.

Operand forms are checked against the admitted catalogue forms; the tool does
not treat register LOAD as a copy. Boolean branches test zero versus every
nonzero integer. Comparisons are signed and return exactly zero or one.
Divisions truncate toward zero; remainders follow the dividend's sign.

Each instruction gets a reach predicate. A single topological sweep creates
fresh SSA values, with `(ite reachable new old)` at assignments. Sparse incoming
edge lists model local diamonds and joins without copying register maps or
constructing a register-by-instruction table. Formula definitions refer to
previous symbols rather than recursively expanding expression strings.

## Safety precedes equality

There are no asserted input restrictions or assumed no-overflow conditions.
The first query asks whether *any* input can reach a hazardous operation in
either fragment. Signed add/subtract/multiply compare their exact sign-extended
128-bit result with the sign-extension of the 64-bit result. Division/modulo
check zero and `MIN_INT64 / -1`. Increment/decrement check their signed bounds.
A satisfiable or undecided safety query returns `UNKNOWN` even for an identical
before/after pair. Failing operations are never replaced with wrapped values
and then claimed equivalent.

Shift counts must universally lie in `0..63`. Left shift additionally requires
a nonnegative source and a representable signed result. Right shift additionally
requires a nonnegative source: the owning VM contract leaves negative fill
behavior to the host compiler, so the oracle does not invent a portable result.
Out-of-domain and host-dependent inputs are refused rather than constrained
away. Unreachable hazardous instructions contribute false guarded predicates.

Only after the safety query is `unsat` does a second query ask whether observed
outputs differ. No entry assertions can make this proof vacuous: free initial
registers and all uninterpreted functions remain unconstrained.

## Conservative opaque suffixes

Conversions and calls cannot soundly be functions of integer operands alone:
VALUE carries other payloads and ownership, conversions can partially write
before signalling, and calls can change state and fail. The oracle therefore
transports a complete **uninterpreted semantic State**, not a truncated 64-bit
state ID. The initial State is shared between both fragments. Each scalar write
updates it through shared `store_component_int(State,register,value)` for
ICOPY, checked add/subtract/multiply, increment/decrement and Boolean
canonicalization, or through distinct `store_set_int` for LOAD and
REG_RETURN_INT-based setters; opaque operations
use shared opcode/operand-specific `opaque_next(State)` and
`opaque_continues(State)` functions. These functions include hidden components,
attributes, ownership, binding, ambient code resolution, numeric context,
ordered external effects, failure state and the environment's input/random
stream. No totality, purity, successful return or absence of cleanup is assumed.
The split follows the owning VM handlers and `set_int` helper: the latter
may retire reference/native payloads, while direct component writes preserve
them. No axiom equates those State stores even when their integer result is
equal. No axioms equate different opcodes, pre-states, calls or conversions.

A normal continuation may execute the next suffix operation; a noncontinuing
outcome preserves its terminal State and suppresses later operations. There
must be no handler that transfers control to another point in the fragment.
Opaque callees must use the same ambient program/environment and must have
defined VM behavior under their actual input contracts; unchecked host UB is
outside admission. Operational caller-PC/layout access is excluded by the
fragment boundary above. A callback, ownership cleanup or propagated signal is
included in the State transition rather than silently discarded.

The admitted opaque operations are register `fcopy`, `scopy`, two-register
`bcopy`, `dcopy`, `copy`, `acopy`; `itof`, `itos`, `stoi`, `dtoi`, `dtof`, `dtos`,
`ftod`; and uncounted `call procedure()` / `call rResult,procedure()`.
`ftoi` is explicitly refused because its finite/in-range precondition is not
established by this abstraction. Counted calls are refused because their
unchecked register window cannot be admitted for every unconstrained count.

Once an opaque instruction appears, the remaining fragment may contain only
opaque instructions, `nop` and operand-free `ret`. Scalar operations or branches
after it are refused: hidden alias/type/control effects cannot invalidate a
cached scalar map. Suffix register observations use `read_int(finalState,reg)`.
The miter also compares complete final State, so congruence can establish an
unchanged conversion/call suffix after identical scalar state construction.
Differences in dead scalar writes before a call may therefore cause `UNKNOWN`;
this conservatism does not create a whole VALUE preservation claim.
An opaque `sat` is an abstract distinction and always returns `UNKNOWN`.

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
The solver encoding follows the official
[SMT-LIB bitvector theory](https://smt-lib.org/theories-FixedSizeBitVectors.shtml)
and [QF_UFBV logic](https://smt-lib.org/logics-all.shtml#QF_UFBV).

The [Z3 bitvector guide](https://microsoft.github.io/z3guide/docs/theories/Bitvectors/)
explains why signedness belongs to the selected operation rather than the
bitvector sort. The oracle selects signed comparisons/division explicitly.
