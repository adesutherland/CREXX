# Metadata And Introspection

These instructions expose breakpoint parent-frame inspection (`linkparent` in
`RXOP_CAP_CORE`) and module reflection, dynamic RXBIN loading, and raw
instruction/metadata decoding (`metaloadmodule` through `metaloadcalleraddr` in
`RXOP_CAP_REFLECTION`, `0x0207..0x0211`, opcodes `519..529`). Module numbers are
one-based and raw instruction-stream slot addresses are zero-based.

## `linkparent`

Temporarily bind a local register in a breakpoint handler frame to a register in
the suspended parent frame (`RXOP_CAP_CORE`).

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0130` | `linkparent rLocal,rIndex` | Link `rLocal` to parent-frame register `rIndex.int`. |

### Operands And Semantics

`rIndex.int` supplies a zero-based register index in the immediate suspended
parent frame. `linkparent` rebinds `rLocal`'s register pointer so reads and
writes through `rLocal` access the parent frame's complete register value
(including attributes, type metadata, and flags). `unlink rLocal` restores the
handler frame's own local register storage.

`linkparent` is strictly reserved for active `BREAKPOINT` interrupt handler
frames (installed via `bpon`). It cannot be used from ordinary procedure frames
or from non-breakpoint signal/interrupt handler frames.

### Signals

Triggers a mandatory untrappable panic (`INVALID_ARGUMENTS` or `OUT_OF_RANGE`,
`RXSC_TERMINAL`) if invoked from a root frame, an ordinary call frame, or a
non-breakpoint interrupt frame, or if `rIndex.int` is negative or outside the
parent frame's register count.

### Example

<!-- rxas-example name="metadata-linkparent" test="assemble" -->
```rxas
.globals=0

main() .locals=1
    load r0,42
    bpon bp_handler()
    bpoff
    ret

bp_handler() .locals=2
    bpoff
    load r1,0
    linkparent r0,r1
    unlink r0
    ret
```

### Related

`bpon`, `bpoff`, `link`, `unlink`.

## `metadecodeinst`

Decode an opcode number into a seven-field instruction-description object.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x020b` | `metadecodeinst rDescription,rOpcode` | Look up the VM instruction metadata map. |

### Operands And Semantics

The destination is cleared and receives seven attributes: opcode integer,
instruction name string, description string, operand count, and the three
operand-type codes. `rOpcode` supplies an integer and remains unchanged.

### Signals

There is no opcode-range check or VM signal; `rOpcode` must be a valid metadata
map index. Attribute allocation failure is fatal.

### Example

<!-- rxas-example name="metadata-metadecodeinst" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,48
    metadecodeinst r0,r1
    ret
```

### Related

`metaloadinst`, `metaloadioperand`, `metaloadsoperand`.

## `metaloadcalleraddr`

Build a two-field object identifying the current procedure's call site.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0211` | `metaloadcalleraddr rAddress` | Store `[caller module, return address]`. |

### Operands And Semantics

The destination is cleared and receives two integer attributes. Attribute zero
is the caller module number; attribute one is the return program-counter offset
within the caller module. In a root frame, both fields are `-1`. No source
register is read.

### Signals

This instruction does not signal. Attribute-allocation failure is fatal.

### Example

<!-- rxas-example name="metadata-metaloadcalleraddr" test="run" -->
```rxas
.globals=0

main() .locals=1
    call worker()
    ret

worker() .locals=1
    metaloadcalleraddr r0
    ret
```

### Related

`metaloadmodule`, `metaloadinst`.

## `metaloaddata`

Load all metadata records attached to one instruction address in a module.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0210` | `metaloaddata rMetadata,rModule,rAddress` | Decode metadata at `rAddress.int`. |

### Operands And Semantics

`rModule` is a one-based loaded-module number and `rAddress` is a zero-based raw
instruction address. The destination is cleared; its integer payload and
attribute count become the number of records found. Each attribute is a tagged
metadata value. Implemented tags are `.meta_source_step`, `.meta_trace_event`,
`.meta_func`, `.meta_reg`, `.meta_const`, `.meta_clear`, `.meta_interface`,
`.meta_implements`, `.meta_member`, `.meta_inline`, and `.meta_provider`, with their stored fields
in binary-record order. Class and attribute records are currently returned as
cleared, untagged entries. No match leaves an empty value with integer zero.

### Signals

There is no module or address bounds check and no translated VM signal. Inputs
must identify a loaded module and a valid address domain; allocation failure is
fatal.

### Example

<!-- rxas-example name="metadata-metaloaddata" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,1
    load r2,0
    metaloaddata r0,r1,r2
    ret
```

### Related

`metaloadinst`, `metaloadmodule`, `metadecodeinst`.

## `metaloadedmodules`

Build an array containing every module name currently loaded in the VM.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0208` | `metaloadedmodules rArray` | Enumerate modules in runtime number order. |

### Operands And Semantics

The destination is cleared, resized to `context.num_modules`, and receives one
module-name string per attribute. Its integer payload is also set to the count,
following the cREXX array convention. Attribute index zero corresponds to
one-based module number one.

### Signals

The instruction raises no VM signal; allocation failure in the legacy
attribute allocator is fatal.

### Example

<!-- rxas-example name="metadata-metaloadedmodules" test="run" -->
```rxas
.globals=0

main() .locals=1
    metaloadedmodules r0
    ret
```

### Related

`metaloadmodule`, `metaloadedprocs`.

## `metaloadedprocs`

Build an array describing every procedure record in a loaded module.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0209` | `metaloadedprocs rArray,rModule` | Enumerate all procedure constants. |

### Operands And Semantics

`rModule` is one-based. The cleared destination receives one two-attribute
entry per procedure: procedure name and runtime procedure pointer. Its integer
payload equals the number of entries. Imported/internal procedure records are
included when present in the module procedure chain.

### Signals

There is no module-number bounds signal; invalid numbers access outside the
module array. Allocation failure is fatal.

### Example

<!-- rxas-example name="metadata-metaloadedprocs" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,1
    metaloadedprocs r0,r1
    ret
```

### Related

`metaloadedmodules`, `metaloadmodule`.

## `metaloadfoperand`

Load a float constant referenced by one raw operand slot.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x020d` | `metaloadfoperand rFloat,rModule,rAddress` | Resolve the slot's constant-pool index as `FLOAT_CONST`. |

### Operands And Semantics

The one-based module and raw slot address select an index into that module's
constant pool. The decoded binary64 value replaces the destination float
payload. Source registers are unchanged.

### Signals

No module, address, pool-index, or constant-type validation is performed;
incompatible inputs are undefined behavior.

### Example

<!-- rxas-example name="metadata-metaloadfoperand" test="assemble" -->
```rxas
.globals=0

main() .locals=3
    load r1,1
    load r2,1
    metaloadfoperand r0,r1,r2
    ret
```

### Related

`metaloadioperand`, `metaloadsoperand`, `metadecodeinst`.

## `metaloadinst`

Read an opcode from a loaded module's raw expanded instruction stream.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x020a` | `metaloadinst rOpcode,rModule,rAddress` | Read the instruction slot at an address. |

### Operands And Semantics

`rModule` is one-based and `rAddress` is a raw `bin_code` slot index, not an
instruction ordinal. The opcode field is written to `rOpcode`'s integer
payload; sources are unchanged.

### Signals

No module/address bounds or slot-kind check is performed. Invalid inputs are
undefined behavior rather than a catchable signal.

### Example

This low-level example is assembly-tested because stable raw addresses depend
on the assembled module layout.

<!-- rxas-example name="metadata-metaloadinst" test="assemble" -->
```rxas
.globals=0

main() .locals=3
    load r1,1
    load r2,0
    metaloadinst r0,r1,r2
    ret
```

### Related

`metadecodeinst`, `metaloadioperand`, `metaloaddata`.

## `metaloadioperand`

Read an integer or index value from one raw operand slot.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x020c` | `metaloadioperand rValue,rModule,rAddress` | Read the slot's `iconst` field. |

### Operands And Semantics

The module number is one-based and the address is a raw slot index, normally
the operand slot following an instruction. The slot bits are interpreted as a
VM integer/index and written to the destination integer payload.

### Signals

No module, address, or operand-type validation is performed. Callers must first
decode the instruction and select a compatible slot.

### Example

<!-- rxas-example name="metadata-metaloadioperand" test="assemble" -->
```rxas
.globals=0

main() .locals=3
    load r1,1
    load r2,1
    metaloadioperand r0,r1,r2
    ret
```

### Related

`metaloadinst`, `metadecodeinst`, `metaloadfoperand`.

## `metaloadmodule`

Load and link an RXBIN module named by a string register at runtime.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0207` | `metaloadmodule rModule,rPath` | Load `rPath` and return the loader's module result. |

### Operands And Semantics

The VM NUL-terminates `rPath`'s private string buffer, calls the module loader,
prepares threaded dispatch tables for newly loaded modules when required, and
relinks the runtime on success. `rModule` receives the loader result, described
by the assembler as the one-based number of the last loaded module.

### Signals

This opcode does not translate loader failure into a VM signal; callers inspect
the integer result. Dispatch-table allocation failure is fatal.

### Example

The example is assembly-tested because a portable repository example cannot
name an additional runtime RXBIN that exists in every installation.

<!-- rxas-example name="metadata-metaloadmodule" test="assemble" -->
```rxas
.globals=0

main() .locals=2
    load r1,"library.rxbin"
    metaloadmodule r0,r1
    ret
```

### Related

`metaloadedmodules`, `metaloadedprocs`.

## `metaloadpoperand`

Load the procedure name referenced by one raw procedure operand slot.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x020f` | `metaloadpoperand rName,rModule,rAddress` | Resolve a `PROC_CONST` and copy its name. |

### Operands And Semantics

The module is one-based and the address is a raw operand slot whose index must
refer to a procedure constant. The destination string is replaced. This
returns only the name, not a callable procedure object.

### Signals

The VM performs no bounds or constant-type checks. The documented name-only
result reflects the current implementation's explicit incomplete-function
comment.

### Example

<!-- rxas-example name="metadata-metaloadpoperand" test="assemble" -->
```rxas
.globals=0

main() .locals=3
    load r1,1
    load r2,1
    metaloadpoperand r0,r1,r2
    ret
```

### Related

`metaloadsoperand`, `metaloadedprocs`, `metadecodeinst`.

## `metaloadsoperand`

Load a string constant referenced by one raw operand slot.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x020e` | `metaloadsoperand rString,rModule,rAddress` | Resolve the slot index as `STRING_CONST`. |

### Operands And Semantics

The one-based module and raw operand address select a constant-pool record. The
destination string is replaced from that constant;
source registers remain unchanged.

### Signals

No bounds, pool-index, or constant-type check is performed. Callers must decode
the instruction and operand format first.

### Example

<!-- rxas-example name="metadata-metaloadsoperand" test="assemble" -->
```rxas
.globals=0

main() .locals=3
    load r1,1
    load r2,1
    metaloadsoperand r0,r1,r2
    ret
```

### Related

`metaloadfoperand`, `metaloadpoperand`, `metadecodeinst`.
