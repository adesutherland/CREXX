# Retained native compiler experiment

This directory keeps readable source for the native compiler experiment that
was separated from the production `compiler/`. It is dormant: normal builds,
installation and tests use the production compiler. The existing
[toolchain plan](../level-l/toolchain/PLAN.md#active-strategy) owns the research
scope and any future resumption; this directory is not a second delivery plan.

The source baseline is develop commit
`5b1542d95461b89621632908f159b552b3f2032a`. The materialized replacement files
come from the experiment at `1c6d3705e5cb129c15d32678dbab52bc9dd10c8d`.
The scheduling update removes elapsed-time limits from the retained CMake
tests while preserving the experiment's workloads and expected results.
Paths beneath this directory have their original repository-relative layout.
For an unchanged file, use the named baseline's file; for a materialized path,
use the readable file here. This defines one retained source overlay rather
than two complete compiler trees to maintain. There are no default build or
installation registrations for it. Its documentation uses original root-relative
relationships and is read in that source layout when reconstructing the overlay.

The retained source includes the argument passing model, evaluation-time VALUE
captures, live METHOD/EXPOSE locators, aggregate return and receiver ownership,
inline scalar specialization and predicates, and direct typed attribute
emission. The design lives in
[the retained inlining guide](compiler/docs/inlining_design.md),
[emitter guide](compiler/docs/emitter_architecture.md) and
[argument reference](docs/books/crexx_language_reference/procedures_and_arguments.md).
The source files here are complete replacements, not patches or references to
an inaccessible historical implementation. Unchanged parser, validation,
build-system and support files continue to come from the explicit baseline.

Changed source fixtures, structural checks, independently handwritten RXAS
witnesses and expected runtime output remain under `compiler/tests/`. They
preserve the experimental contracts, including VALUE/EXPOSE differences,
once-only receiver selection, nested return ownership, cleanup and code shape.
The prior generated RXAS and parsing golden corpus is intentionally not copied:
it was under review and is not an independent acceptance oracle for resumed
research. Reconstructing the source overlay does not qualify that corpus or
make every retained historical registration a current passing test. Review the
handwritten witnesses and reselect a bounded check scope before resumption.
The historical CMake test definitions are retained as source context and are
not included by the production build. The two retained `langtools/tests/`
checkers also preserve the experimental argument/attribute code-shape account;
production checkers accept linked field operations as well as direct forms.

The three `lib/rxfnsb/` files retain compensations for the experimental call
model: writable response formals, native response EXPOSE metadata, and output
adapters that forward to a dispatch-owned endpoint. Production uses the develop
versions. The retained library guide also includes the previously uncommitted
request-adapter repair proposal; that proposal was not an implemented or
qualified solution. Existing compiled ADDRESS callers lost direct stem/sandbox
writes when paired with the experimental library, even when the provider
returned no update records. Any resumed experiment must preserve the original
caller-owned maps and separately qualify old compiled callers, fresh callers,
native reads/writes, direct Rexx growth/shrink and expired-reference refusal.
Rebuilding the callers does not establish binary compatibility.

The published native compiler also has a known object VALUE isolation defect.
In `inline_test_object_const_arg_mutation`, calling a setter through a plain
formal changes the caller's field from `seed` to `changed`. In
`inline_test_class_methods`, the plain formal in `update` similarly exposes
`gamma`. Preserve these witnesses when evaluating the experimental call model.
Its acceptance requires both VALUE isolation and old ADDRESS caller compatibility.

Production independently retains the following correctness repairs on the
unchanged develop compiler architecture:

- Implicit scalar constants require an initializer that dominates every value
  read in its verified instruction region; branch/loop defaults and escaped
  storage remain runtime values (`9a5d9262e`, refined in production).
- Each ordinary or inlined factory starts with a fresh receiver before
  attribute allocation (`7936bebbe`).
- Binary spans validate before replacement and use overlap-safe owned slicing
  (`75ba7d1cb`).
- Captured attribute locators keep their authored receiver scope, and cloned
  return assignments keep caller destinations distinct from callee attribute
  reads (`f15ec2cf6`, `1fcb34ca6`).

Their production fixtures and enduring contracts remain with `compiler/`.
Experimental call modes, typed attribute emission and additional optimization
policy are not production prerequisites for those fixes. Local source
separation is not compiler-wide, platform, performance, sanitizer or release
qualification.
