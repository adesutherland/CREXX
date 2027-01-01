## Level B signal objects

`signal.crexx` defines the typed Level B condition objects used by signal
handlers and the action values returned by action-aware handlers. It is runtime
support for Level B; it is not a Level C Classic BIF.

## Public condition contract

`.signal(name, message="")` creates a message-only `.standard_signal`. Names are
normalized to uppercase. `code()` maps every VM signal name to its integer
runtime code; `SYNTAX` is an alias for `ERROR` (code 3), and an unknown name maps
to `INVALID_SIGNAL_CODE` (code 13). Raising an unknown dynamic name terminates
with `INVALID_SIGNAL_CODE` and bypasses handlers; explicitly requesting that
valid event name remains catchable. The concurrency runtime uses
`CHANNEL_ERROR` (code 26) for catchable channel/class lifecycle failures and
`TASK_FAILURE` (code 27) for typed task-result demand failures.
`CANCEL` (code 18) is the existing catchable task-cancellation event. Typed
named and catch-all handlers can clean up then relay it; strong `KILL` remains
uncatchable and relies on native terminal teardown.
The compiled Classic runtime reserves `CLASSIC_SYNTAX` (code 28) and
`CLASSIC_CONDITION` (code 29). The latter carries a typed condition payload;
neither name changes Level B's `SYNTAX` alias for `ERROR` (code 3).

The `.signal` methods are:

| Method | Type | Meaning |
| --- | --- | --- |
| `name()` | `.string` | Canonical condition name |
| `code()` | `.int` | VM signal code |
| `module()` | `.int` | One-based originating module, or zero when absent |
| `address()` | `.int` | Originating RXAS address, or zero when absent |
| `message()` | `.string` | String message view |
| `payload()` | `.object` | Object view of the payload slot |
| `file()` | `.string` | Closest preceding source file, or blank |
| `line()` | `.int` | Source line, or zero |
| `column()` | `.int` | Active source column, or zero |
| `source()` | `.string` | Whole authored source line, or blank |

Message-only `.standard_signal` values have no runtime origin, so their
module/address/line/column methods return zero and file/source return blank.

## Runtime transport

The VM passes a six-slot single-domain interrupt object to a procedure handler:
code, module, address, name, message, and payload. `.runtime_signal_raw` maps
those physical slots with explicit register views (`1..6`). `.runtime_signal`
wraps the raw object behind the public `.signal` interface and resolves source
metadata only when the file/line/column/source methods are requested.

The raw class and `runtime_signal.set_raw()` are runtime/compiler transport, not
ordinary application construction APIs. Their attribute order and register
views must remain aligned with `rxsignal_populate_raw_interrupt()` in the VM.

## Handler actions

Action-aware handlers return one of:

```rexx
return .signalaction.skip()
return .signalaction.fail()
```

`kind()` returns `skip` or `fail`. Skip resumes after the faulting instruction
and fail propagates the condition. Instruction-level retry is deliberately not
provided; use an explicit source-level loop for retryable work.

## Typed relay after cleanup

`rxfnsb.signalrelay(problem: .signal)` re-emits a bound VM condition with its
original typed payload and source origin through SIGNALORIGIN. It centralizes
the literal-tag dispatch for runtime cleanup adapters. A constructed message-only
signal cannot fabricate that origin and is refused by the VM. If an enclosing
handler skips the relayed event, the cleanup adapter must return.

Cleanup selectors should preserve normally ignored notifications such as
POSIX_CHLD. This helper adds no general finally/resume semantics to arbitrary
outer handlers for ignored OS events. Shared process/host cleanup selectors
and generated Classic RXAS include CANCEL; this does not add finally semantics
for KILL, VM destruction or external process termination.

## Coverage and performance

`lib/rxfnsb/tests_functional/ts_signal.crexx` covers the public factory provider,
the complete name/code table, all action factories, raw transport views, the
runtime wrapper, populated source metadata in the unoptimized image, and the
documented blank/zero metadata results in the source-stripped optimized image.
Compiler-exit and VM RXAS tests separately cover syntax lowering, handler
diagnostics, scope, and dispatch modes.

The name/code mapping uses a static string SELECT so optimized RXAS can use one
packed dispatch table instead of repeating a long comparison ladder. Ordinary
field access is constant-time. Source metadata lookup is a closest-preceding
linear scan and runs only when a handler requests source information.
