# Data Movement And Conversion

These instructions copy, transfer, clear, load, bind, or inspect/update status
flags on register values. Under the `RXAS 1.0` union-only register discipline,
each register holds at most one active value domain (`empty`, `int`, `float`,
`decimal`, `string`, `binary`, `object`, or `ref`) plus its `uint32_t` status
flags; full-value copy and move transfer the active domain, attributes, object
type, flags, and reference association together.

## `copy`

Deep-copy a complete value while leaving the source intact.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0005` | `copy rDestination,rSource` | Replace destination with an independent copy. |

### Operands And Semantics

The destination's existing storage is replaced by copies of scalar, decimal,
string and binary payloads, attributes recursively, object type,
status flags, and reference payload/identity state. Mutable buffers and
attributes are not aliased to the source. Self-copy is safe.

### Signals

There is no translated VM signal; allocation failure is fatal.

### Example

<!-- rxas-example name="movement-copy" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"value"
    copy r0,r1
    ret
```

### Related

`move`, `load`, `icopy`, `fcopy`, `scopy`, `dcopy`, `bcopy`.

## `erase`

Reset a register to the VM's empty value state.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0118` | `erase rValue` | Clear every value component. |

### Operands And Semantics

The register releases or clears scalar storage, decimal/string/binary payloads,
attributes, object type, flags, and reference associations, then
becomes a zero/empty value. The operation is semantically the same as `null`.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="movement-erase" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,"temporary"
    erase r0
    ret
```

### Related

`null`, `move`, `refexpire`.

## `getflags`

Read selected readable status-flag bits from a register value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0120` | `getflags rFlags,rValue,mask` | Store `rValue.readable_flags & mask` into `rFlags.int`. |

### Operands And Semantics

`mask` is converted to a 32-bit unsigned mask intersected with
`RXFLAG_READABLE_MASK`, so the reserved sign bit is never returned. The result
includes any selected readable VM-private, compiler-ABI, protected-language,
library, and user flag bits. Only `rFlags`' integer payload changes; `rValue`
and its flags are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="movement-getflags" test="run" -->
```rxas
.globals=0

main() .locals=2
    setflags r1,512
    getflags r0,r1,512
    ret
```

### Related

`setflags`, `brflags`.

## `load`

Load a literal value into a register or rebind one register slot to another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0001` | `load rDestination,integer` | Set integer payload (`RXOP_CAP_CORE`). |
| `0x0002` | `load rDestination,float` | Set float payload (`RXOP_CAP_CORE`). |
| `0x0003` | `load rDestination,"string"` | Set string payload from constant (`RXOP_CAP_CORE`). |
| `0x0004` | `load rDestination,rSource` | Rebind destination slot to source value (`RXOP_CAP_CORE`). |
| `0x008b` | `load rDestination,binary` | Replace binary payload with literal bytes (`RXOP_CAP_CORE`). |
| `0x01bd` | `load rDestination,decimal` | Whole-register load of decimal constant through the decimal provider (`RXOP_CAP_DECIMAL`). |

### Operands And Semantics

Literal `load` forms (`integer`, `float`, `"string"`, `binary`, and `decimal`)
perform whole-register replacement: stale payloads in other value domains,
attributes, and public/readable status flags on `rDestination` are cleared,
leaving only the loaded domain populated (`RXOP_COMPONENT_ALL` cleared; decimal
literals round to the current numeric context). The register-to-register form
changes the frame's register-pointer table persistently: later reads and writes
through `rDestination` access the same complete value as `rSource` until another
binding operation changes it (`copy` creates an independent value instead).

### Signals

Binary allocation failure raises `FAILURE`. Decimal parsing propagates the
decimal plugin's signal. Other forms do not signal.

### Example

<!-- rxas-example name="movement-load" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,42
    ret
```

### Related

`copy`, `link`, `unlink`, `setflags`.

## `move`

Transfer a complete value and its owned storage to another register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0119` | `move rDestination,rSource` | Move the value, then reinitialize source. |

### Operands And Semantics

The destination's old storage is destroyed, then all scalar payloads, buffers,
attributes, type metadata, flags, and reference associations transfer
from the source. The source becomes an empty initialized value. When both
operands resolve to the same value, the instruction is a no-op.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="movement-move" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"value"
    move r0,r1
    ret
```

### Related

`copy`, `erase`, `null`.

## `null`

Reset a register to the VM's empty value state.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0009` | `null rValue` | Clear every value component. |

### Operands And Semantics

All payloads and owned storage, attributes, object metadata,
status flags, and reference associations are cleared or released. The register
remains allocated and can be reused immediately. This has the same runtime
implementation as `erase`.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="movement-null" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,9
    null r0
    ret
```

### Related

`erase`, `move`, `refexpire`.

## `setflags`

Update externally writable or source-writable status-flag bits on a register
value while preserving VM-private flags.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x011e` | `setflags rValue,rRequested,mask` | Masked replacement in source-writable (library/user) flag bands. |
| `0x011f` | `setflags rValue,flags` | Band-aware update of externally writable status-flag bands. |

### Operands And Semantics

In the three-operand masked form (`0x011e`), only bits selected by both `mask`
and `RXFLAG_SOURCE_WRITABLE_MASK` (library plus user bands) are replaced using
the corresponding bits of `rRequested.int`; compiler-ABI, protected-language,
VM-private, reserved, and unselected bits are preserved.

In the two-operand literal form (`0x011f`), `flags` updates externally writable
status-flag bands (`RXFLAG_PUBLIC_WRITABLE_MASK`: compiler-ABI,
protected-language, library, and user bands) while preserving VM-private and
reserved bits. Payloads, attributes, and type metadata remain unchanged in both
forms.

### Signals

Neither form signals.

### Example

<!-- rxas-example name="movement-setflags" test="run" -->
```rxas
.globals=0

main() .locals=2
    setflags r0,512
    load r1,65536
    setflags r0,r1,65536
    ret
```

### Related

`getflags`, `brflags`, `load`.
