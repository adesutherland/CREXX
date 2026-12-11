# Signals, Breakpoints, And Runtime

These `RXOP_CAP_CORE` instructions raise and configure VM signals, manage the
per-frame signal-handler stack, control the persistent breakpoint interrupt, and
expose runtime hashing and build metadata. Signal names are case-sensitive
string constants or, for dynamic `signal` forms, string registers. Handler
settings belong to the current frame and are inherited by child frames on entry.

## `bpoff`

Disable breakpoint delivery.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x011a` | `bpoff` | Clear the pending `BREAKPOINT` bit. |

### Operands And Semantics

There are no operands. The configured breakpoint handler is preserved, but no
further instruction-boundary breakpoint is delivered until `bpon` runs again.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="runtime-bpoff" test="run" -->
```rxas
.globals=0

main() .locals=0
    bpon
    bpoff
    ret
```

### Related

`bpon`, `sigcall`.

## `bpon`

Enable instruction-boundary breakpoint delivery, optionally installing a call
handler first.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0118` | `bpon handler()` | Install `handler` for `BREAKPOINT` and enable delivery. |
| `0x0119` | `bpon` | Enable delivery with the existing handler. |

### Operands And Semantics

The procedure form accepts a linked procedure constant and sets the current
frame's breakpoint response to call it. Both forms set the global pending
breakpoint bit. Breakpoints remain pending across dispatches until `bpoff`;
call handlers therefore normally execute `bpoff` or otherwise control stepping.

### Signals

The instruction itself does not signal. A procedure form must resolve during
assembly/linking; a non-executable handler later raises `FUNCTION_NOT_FOUND`.

### Example

<!-- rxas-example name="runtime-bpon" test="run" -->
```rxas
.globals=0

main() .locals=0
    bpon
    bpoff
    ret
```

### Related

`bpoff`, `sigcall`, `signal`.

## `rxhash`

Compute the conventional 32-bit FNV-1a hash of a string payload.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x012a` | `rxhash rHash,rString,rLength` | Store the hash in `rHash.int`. |

### Operands And Semantics

The VM validates `rString` as UTF-8 and hashes its first `rLength` encoded bytes
in forward order with the 32-bit FNV-1a offset basis and prime. The byte count is
clamped to `0..rString.string_length`; zero or a negative value therefore hashes
the empty byte sequence. The unsigned result is returned as an integer in
`0..4294967295`. Only the destination integer payload is changed; sources are
unchanged.

The stable vectors include `2166136261` for an empty byte sequence and
`440920331` for `"abc"`.

### Signals

Raises `UNICODE_ERROR` when the source register does not contain valid UTF-8.
There is no numeric overflow signal because hashing uses unsigned arithmetic.

### Example

<!-- rxas-example name="runtime-rxhash" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"abc"
    load r2,3
    rxhash r0,r1,r2
    ret
```

### Related

`rxvers`, `strlen`.

## `rxvers`

Return a compact description of the running VM build.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0110` | `rxvers rVersion` | Store platform, pointer width, version, and build date. |

### Operands And Semantics

The destination string becomes four space-separated fields: platform
(`linux`, `windows`, `macOS`, `cms`, or `unknown`), `32` or `64`, the cREXX
version string, and the compile date. No source register is read.

### Signals

This instruction has no translated VM signal. Failure to allocate the returned
string is fatal.

### Example

<!-- rxas-example name="runtime-rxvers" test="run" -->
```rxas
.globals=0

main() .locals=1
    rxvers r0
    ret
```

### Related

`rxhash`.

## `sigbr`

Install a label branch as a signal handler.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x011e` | `sigbr label,"NAME"` | Branch to `label` when `NAME` is selected. |

### Operands And Semantics

The label is an assembler identifier in the current procedure; the signal name
is a string constant. Delivery unwinds to the installing frame and transfers
control to the label. No signal object is bound.

### Signals

Raises `INVALID_SIGNAL_CODE` for an unknown name or `KILL`, which cannot be
masked by a branch handler.

### Example

<!-- rxas-example name="runtime-sigbr" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigbr caught,"OTHER"
    signal "OTHER"
caught:
    ret
```

### Related

`sigcatch`, `sigcallbr`, `signal`.

## `sigcall`

Install a procedure call as a signal handler.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x011f` | `sigcall handler(),"NAME"` | Call `handler` when `NAME` is selected. |

### Operands And Semantics

The handler receives one raw object argument with five attributes: signal code,
module number, instruction address, signal name, and payload/message. Returning
normally resumes after the signal point. Handler configuration is written only
to the current frame.

### Signals

Raises `INVALID_SIGNAL_CODE` for an unknown name or `KILL`. Delivery raises
`FUNCTION_NOT_FOUND` if the linked handler is not executable, and `FAILURE` if
the handler frame cannot be allocated.

### Example

<!-- rxas-example name="runtime-sigcall" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigcall handler(),"OTHER"
    ret

handler() .locals=0
    ret
```

### Related

`sigtrap`, `sigcallbr`, `sigbr`.

## `sigcallbr`

Install a call handler that branches to a label after the handler returns.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0120` | `sigcallbr label,handler(),"NAME"` | Call, then continue at `label`. |

### Operands And Semantics

Delivery first unwinds to the installing frame, fixes the handler's return
address to `label`, then calls the procedure with the five-attribute raw signal
object. A normal handler return therefore continues at the label instead of
after the signal instruction.

### Signals

Raises `INVALID_SIGNAL_CODE` for an unknown name or `KILL`; handler resolution
and allocation can raise `FUNCTION_NOT_FOUND` or `FAILURE` during delivery.

### Example

<!-- rxas-example name="runtime-sigcallbr" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigcallbr after,handler(),"OTHER"
after:
    ret

handler() .locals=0
    ret
```

### Related

`sigcall`, `sigbr`, `signal`.

## `sigcatch`

Install a branch signal handler that also binds a public runtime signal object.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0139` | `sigcatch label,rSignal,"NAME"` | Bind a runtime signal object to `rSignal` and branch to `label` when `"NAME"` is delivered. |

### Operands And Semantics

Delivery unwinds to the installing frame, resets `rSignal`, constructs an
initialized `rxfnsb.runtime_signal` object in `rSignal` carrying the signal
origin, code, name, and payload/message, and transfers control to `label`. The
bound signal object can be inspected by the handler or passed to `sigraiseat` to
re-raise while preserving its original runtime origin.

### Signals

An unknown signal name or `"KILL"` triggers an uncatchable `INVALID_SIGNAL_CODE`
instruction self-error (`INVALID_ARGUMENTS` / `FAILURE` on invalid handler setup
or allocation failure).

### Example

<!-- rxas-example name="runtime-sigcatch" test="run" -->
```rxas
.globals=0

main() .locals=1
    sigcatch caught,r0,"OTHER"
    signal "OTHER","example"
caught:
    ret
```

### Related

`sigbr`, `sigraiseat`, `sigpush`, `sigpop`, `signal`.

## `sighalt`

Configure a signal to stop the VM with a panic diagnostic.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x011c` | `sighalt "NAME"` | Install the normal halt response. |

### Operands And Semantics

The current frame's handler entry is replaced and the corresponding native
interrupt is enabled. Delivery prints the payload/message when present,
otherwise prints the signal and source location, and returns the signal code as
the VM status. `KILL` may be configured this way.

### Signals

Raises `INVALID_SIGNAL_CODE` for an unknown name.

### Example

<!-- rxas-example name="runtime-sighalt" test="run" -->
```rxas
.globals=0

main() .locals=0
    sighalt "OTHER"
    ret
```

### Related

`sigshalt`, `sigignore`, `signal`.

## `sigignore`

Configure a signal to be discarded.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x011b` | `sigignore "NAME"` | Install the ignore response. |

### Operands And Semantics

The current frame's handler entry is cleared to ignore and the corresponding
native interrupt is masked. Pending ignored signals are cleared during the
interpreter's signal scan.

### Signals

Raises `INVALID_SIGNAL_CODE` for an unknown name or `KILL`; `KILL` cannot be
ignored.

### Example

<!-- rxas-example name="runtime-sigignore" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigignore "OTHER"
    signal "OTHER"
    ret
```

### Related

`sighalt`, `sigshalt`, `sigpush`.

## `signal`

Raise a named VM signal immediately, optionally with a message or value payload.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0113` | `signal "NAME"` | Raise a literal-name signal with an empty payload. |
| `0x0115` | `signal "NAME","message"` | Raise with a literal message. |
| `0x0116` | `signal "NAME",rPayload` | Raise with a copied value payload. |
| `0x0135` | `signal rName` | Read the signal name from a register string. |
| `0x0136` | `signal rName,rPayload` | Raise a dynamic-name signal with a copied payload. |

### Operands And Semantics

Register names are NUL-terminated in place if needed; their content otherwise
remains unchanged. Payload values are copied into the pending signal
object. Dispatch then applies the current frame's handler response; non-breakpoint
signals are cleared when selected.

### Signals

An unknown literal or dynamic name raises `INVALID_SIGNAL_CODE` instead. The
eventual handler may ignore, halt, return, branch, or call as configured.

### Example

<!-- rxas-example name="runtime-signal" test="run" -->
```rxas
.globals=0

main() .locals=1
    sigignore "OTHER"
    load r0,"OTHER"
    signal r0
    ret
```

### Related

`signalt`, `sigraiseat`, `sigignore`.

## `signalt`

Raise a literal-name signal only when a register integer is nonzero.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0114` | `signalt "NAME",rCondition` | Raise without a payload if true. |
| `0x0117` | `signalt "NAME","message",rCondition` | Raise with a message if true. |

### Operands And Semantics

The integer payload of `rCondition` is tested; nonzero raises and zero falls
through. Operands are unchanged.

### Signals

When the condition is true, an unknown name becomes `INVALID_SIGNAL_CODE`.
When false, no signal is raised.

### Example

<!-- rxas-example name="runtime-signalt" test="run" -->
```rxas
.globals=0

main() .locals=1
    sigignore "OTHER"
    load r0,1
    signalt "OTHER",r0
    ret
```

### Related

`signal`, `sigraiseat`.

## `sigpop`

Restore the most recently saved handler for one signal in the current frame.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0138` | `sigpop "NAME"` | Remove and restore the latest matching saved entry. |

### Operands And Semantics

The handler stack may interleave different signal names; `sigpop` searches for
the newest matching entry, restores the complete handler configuration, removes
that saved node, and reapplies its native interrupt mode.

### Signals

An unknown name, `KILL`, or a missing matching save terminates the current VM
run with `INVALID_SIGNAL_CODE`. Allocation or native-mode restoration failure
terminates it with `FAILURE`. These instruction self-errors bypass installed
handlers and retain ordinary embedding cleanup.

### Example

<!-- rxas-example name="runtime-sigpop" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigignore "OTHER"
    sigpush "OTHER"
    sighalt "OTHER"
    sigpop "OTHER"
    ret
```

### Related

`sigpush`, `sigignore`.

## `sigpush`

Save one current handler entry on the current frame's handler stack.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0137` | `sigpush "NAME"` | Push a copy of the named handler. |

### Operands And Semantics

The complete response, procedure, label, installing frame, and value-register
binding are saved. The active handler is not changed. This supports block-scoped
handler replacement; remaining saved entries are cleaned up at frame teardown.

### Signals

An unknown name or `KILL` terminates the current VM run with
`INVALID_SIGNAL_CODE`. Failure to allocate the saved entry terminates it with
`FAILURE`. These instruction self-errors bypass installed handlers and retain
ordinary embedding cleanup. Validation and allocation complete before the save
is published.

### Example

<!-- rxas-example name="runtime-sigpush" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigignore "OTHER"
    sigpush "OTHER"
    sigpop "OTHER"
    ret
```

### Related

`sigpop`, `sigignore`.

## `sigraiseat`

Raise a named VM signal with a payload at the origin captured by a bound runtime
signal object.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x019c` | `sigraiseat "NAME",rPayload,rOrigin` | Raise `"NAME"` with copied `rPayload` using runtime signal origin `rOrigin`. |

### Operands And Semantics

`"NAME"` is a literal signal-name string, `rPayload` supplies a value payload
copied into the raised event, and `rOrigin` must hold a valid bound
`rxfnsb.runtime_signal` object (such as one bound by `sigcatch`). The raised
signal preserves the origin module and instruction address recorded in `rOrigin`
rather than overwriting the origin with the `sigraiseat` site.

### Signals

An unknown signal name or malformed/unbound `rOrigin` object triggers an
uncatchable `INVALID_SIGNAL_CODE` or `INVALID_ARGUMENTS` instruction self-error.
Otherwise the requested signal `"NAME"` is delivered through normal frame
handler policy.

### Example

<!-- rxas-example name="runtime-sigraiseat" test="run" -->
```rxas
.globals=0

main() .locals=2
    sigcatch first,r0,"OTHER"
    signal "OTHER","initial"
first:
    sigignore "OTHER"
    load r1,"wrapped"
    sigraiseat "OTHER",r1,r0
    ret
```

### Related

`sigcatch`, `signal`, `signalt`.

## `sigshalt`

Configure a signal to stop the VM successfully without a panic diagnostic.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x011d` | `sigshalt "NAME"` | Install the silent-halt response. |

### Operands And Semantics

The current frame's handler entry is replaced and the corresponding native
interrupt is enabled. Delivery terminates interpretation with status zero and
does not print the signal payload. `KILL` may be configured this way.

### Signals

Raises `INVALID_SIGNAL_CODE` for an unknown name.

### Example

<!-- rxas-example name="runtime-sigshalt" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigshalt "OTHER"
    ret
```

### Related

`sighalt`, `sigignore`, `signal`.

## `sigtrap`

Install an action-aware procedure call as a signal handler.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0134` | `sigtrap handler(),"NAME"` | Call `handler()` on `"NAME"` and interpret its returned action string. |

### Operands And Semantics

The handler procedure receives the raw five-attribute signal record (signal
code, module number, instruction address, signal name, and payload/message). Its
returned string selects the continuation action: `"__rxsignal_skip"` resumes
execution after the signaling instruction, while `"__rxsignal_fail"` (or any
missing/unrecognized action string) selects the panic/halt path. Handler
configuration is written only to the current frame.

### Signals

An unknown signal name or `"KILL"` triggers an uncatchable `INVALID_SIGNAL_CODE`
instruction self-error (`INVALID_ARGUMENTS` / `FAILURE` on invalid handler setup
or allocation failure). During delivery, an unresolved handler raises
`FUNCTION_NOT_FOUND` and frame-allocation failure raises `FAILURE`.

### Example

<!-- rxas-example name="runtime-sigtrap" test="run" -->
```rxas
.globals=0

main() .locals=0
    sigtrap handler(),"OTHER"
    signal "OTHER"
    ret

handler() .locals=0
    ret "__rxsignal_skip"
```

### Related

`sigcall`, `sigcallbr`, `sigcatch`, `signal`.
