# Arrays, Attributes, References, And Objects

These `RXOP_CAP_CORE` instructions manage attribute-backed arrays and objects,
native associative stems, live register/argument/attribute bindings, first-class
storage references, and runtime object type, initialization, and dispatch
metadata.

All attribute-indexing instructions in `RXAS 1.0` (`attrlink`, `attrins`,
`attrdel`, `attrgeti`, `attrgetf`, `attrgets`, `attrseti`, `attrsetf`, and
`attrsets`) are strictly **one-based** (`1..num_attributes`, or
`1..num_attributes+1` for `attrins`). `link*` instructions rebind storage
pointers rather than copying payloads; `unlink` restores retained base local
storage without copy-back. Reference values (`refmake`, `refcopy`, `reflink`,
`refvalid`, `refsame`, `refexpire`) track storage lifetime and raise
`REFERENCE_INVALID` when a dereferencing operation encounters expired storage.

<a id="typed-scalar-components"></a>

Typed attribute accessors (`attrgeti`, `attrgetf`, `attrgets`, `attrseti`,
`attrsetf`, and `attrsets`) read or write one existing child component directly
without creating an alias register or growing the object. Index and source
values are captured before any destination write. Out-of-range indexes outside
`1..num_attributes` trigger a mandatory untrappable `OUT_OF_RANGE` bounds panic
(`RXSC_TERMINAL`), as do out-of-range counts/indexes on `attrlink`, `setattrs`,
`minattrs`, and `linkarg`. Variable-range edits `attrins` and `attrdel` raise a
trappable `OUT_OF_RANGE` signal (`RXSC_STATIC`).

## `attrdel`

Delete a strict one-based range of logical attributes from an object.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x013e` | `attrdel rObject,rIndex,rCount` | Delete `rCount` attributes starting at one-based `rIndex`. |
| `0x013f` | `attrdel rObject,rIndex,count` | Register one-based index, literal count. |
| `0x0140` | `attrdel rObject,index,rCount` | Literal one-based index, register count. |
| `0x0141` | `attrdel rObject,index,count` | Literal one-based index and count. |

### Operands And Semantics

Removes `count` attributes starting at one-based position `index` and shifts
later attributes left. Removed child storage is reset and references to it
expire. Existing links move with surviving attribute slots. For a zero count,
valid positions are `1..num_attributes+1`.

### Signals

Raises trappable `OUT_OF_RANGE` for an index less than one, a negative count, or
a range extending past `rObject`'s logical attribute count.

### Example

<!-- rxas-example name="attributes-attrdel" test="run" -->
```rxas
.globals=0

main() .locals=1
    setattrs r0,3
    attrdel r0,2,1
    ret
```

### Related

`attrins`, `setattrs`, `getattrs`.

## `attrgetf`

Read an existing one-based attribute's float component into a destination
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x019f` | `attrgetf rDest,index,rObject` | Read float component from literal one-based attribute `index`. |
| `0x01a0` | `attrgetf rDest,rIndex,rObject` | Read float component from register one-based attribute `rIndex`. |

### Operands And Semantics

Follows the [typed component contract](#typed-scalar-components): reads only the
float component of attribute `1..num_attributes` on `rObject` into
`rDest.float`, leaving `rObject`, `rIndex`, and other destination components
unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the one-based index is outside `1..num_attributes`.

### Example

<!-- rxas-example name="attributes-attrgetf" test="run" -->
```rxas
.globals=0

main() .locals=2
    setattrs r1,1
    attrsetf r1,1,2.5
    attrgetf r0,1,r1
    ret
```

### Related

`attrsetf`, `attrgeti`, `attrgets`, `attrlink`.

## `attrgeti`

Read an existing one-based attribute's integer component into a destination
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x019d` | `attrgeti rDest,index,rObject` | Read integer component from literal one-based attribute `index`. |
| `0x019e` | `attrgeti rDest,rIndex,rObject` | Read integer component from register one-based attribute `rIndex`. |

### Operands And Semantics

Follows the [typed component contract](#typed-scalar-components): reads only the
64-bit integer (or Boolean integer) component of attribute `1..num_attributes`
on `rObject` into `rDest.int`, preserving all other destination components,
ownership, and flags.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the one-based index is outside `1..num_attributes`.

### Example

<!-- rxas-example name="attributes-attrgeti" test="run" -->
```rxas
.globals=0

main() .locals=2
    setattrs r1,1
    attrseti r1,1,42
    attrgeti r0,1,r1
    ret
```

### Related

`attrseti`, `attrgetf`, `attrgets`, `attrlink`.

## `attrgets`

Read an existing one-based attribute's string component into a destination
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01a1` | `attrgets rDest,index,rObject` | Read string component from literal one-based attribute `index`. |
| `0x01a2` | `attrgets rDest,rIndex,rObject` | Read string component from register one-based attribute `rIndex`. |

### Operands And Semantics

Follows the [typed component contract](#typed-scalar-components): copies the
logical string bytes, length, and UTF/normalization certificates from attribute
`1..num_attributes` on `rObject` into `rDest`, preserving unrelated destination
status bits and components.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the one-based index is outside `1..num_attributes`.

### Example

<!-- rxas-example name="attributes-attrgets" test="run" -->
```rxas
.globals=0

main() .locals=2
    setattrs r1,1
    attrsets r1,1,"hello"
    attrgets r0,1,r1
    ret
```

### Related

`attrsets`, `attrgeti`, `attrgetf`, `attrlink`.

## `attrins`

Insert cleared attributes before a one-based logical position.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x013a` | `attrins rObject,rIndex,rCount` | Insert `rCount` attributes before one-based `rIndex`. |
| `0x013b` | `attrins rObject,rIndex,count` | Register one-based index, literal count. |
| `0x013c` | `attrins rObject,index,rCount` | Literal one-based index, register count. |
| `0x013d` | `attrins rObject,index,count` | Literal one-based index and count. |

### Operands And Semantics

Valid one-based positions are `1..num_attributes+1`; position
`num_attributes+1` appends at the end. Existing attribute storage pointers,
values, links, and reference identities shift right with their logical elements,
and newly inserted slots receive cleared storage. A zero count is a no-op after
position validation.

### Signals

Raises trappable `OUT_OF_RANGE` for an index less than one, a negative count, a
position past `num_attributes+1`, or size arithmetic overflow.

### Example

<!-- rxas-example name="attributes-attrins" test="run" -->
```rxas
.globals=0

main() .locals=1
    setattrs r0,2
    attrins r0,2,1
    ret
```

### Related

`attrdel`, `setattrs`, `minattrs`.

## `attrlink`

Rebind a local register to a one-based attribute storage slot on an object.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0098` | `attrlink rLocal,rObject,rIndex` | Link `rLocal` to one-based attribute `rIndex.int` of `rObject`. |
| `0x0099` | `attrlink rLocal,rObject,index` | Link `rLocal` to literal one-based attribute `index` of `rObject`. |

### Operands And Semantics

`rLocal` becomes a live storage alias of the selected one-based attribute
(`1..num_attributes`). Reads and writes through `rLocal` directly observe and
mutate that attribute until `unlink rLocal` restores the local register's
frame-owned base storage.
On `ret` or a signal that unwinds the frame, its local links disappear without copying or destroying the aliased attribute or caller storage, and every register in a surviving frame must retain a valid binding.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the one-based index is less than one or greater than `rObject`'s logical
attribute count.

### Example

<!-- rxas-example name="attributes-attrlink" test="run" -->
```rxas
.globals=0

main() .locals=2
    setattrs r1,1
    attrlink r0,r1,1
    load r0,"value"
    unlink r0
    ret
```

### Related

`unlink`, `link`, `attrgeti`, `attrseti`, `setattrs`, `minattrs`.

## `attrsetf`

Write a float component directly into an existing one-based attribute.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01a7` | `attrsetf rObject,index,rSource` | Literal one-based index, float register source. |
| `0x01a8` | `attrsetf rObject,rIndex,rSource` | Register one-based index, float register source. |
| `0x01a9` | `attrsetf rObject,index,float` | Literal one-based index, float literal source. |
| `0x01aa` | `attrsetf rObject,rIndex,float` | Register one-based index, float literal source. |

### Operands And Semantics

Follows the [typed component contract](#typed-scalar-components): updates only
the float component of attribute `1..num_attributes` on `rObject` without
creating an alias register or resizing `rObject`.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the one-based index is outside `1..num_attributes`.

### Example

<!-- rxas-example name="attributes-attrsetf" test="run" -->
```rxas
.globals=0

main() .locals=1
    setattrs r0,1
    attrsetf r0,1,3.14
    ret
```

### Related

`attrgetf`, `attrseti`, `attrsets`, `setattrs`.

## `attrseti`

Write an integer component directly into an existing one-based attribute.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01a3` | `attrseti rObject,index,rSource` | Literal one-based index, integer register source. |
| `0x01a4` | `attrseti rObject,rIndex,rSource` | Register one-based index, integer register source. |
| `0x01a5` | `attrseti rObject,index,integer` | Literal one-based index, integer literal source. |
| `0x01a6` | `attrseti rObject,rIndex,integer` | Register one-based index, integer literal source. |

### Operands And Semantics

Follows the [typed component contract](#typed-scalar-components): updates only
the 64-bit integer component of attribute `1..num_attributes` on `rObject`
without creating an alias register or resizing `rObject`.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the one-based index is outside `1..num_attributes`.

### Example

<!-- rxas-example name="attributes-attrseti" test="run" -->
```rxas
.globals=0

main() .locals=1
    setattrs r0,1
    attrseti r0,1,35
    ret
```

### Related

`attrgeti`, `attrsetf`, `attrsets`, `setattrs`.

## `attrsets`

Write a string component directly into an existing one-based attribute.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01ab` | `attrsets rObject,index,rSource` | Literal one-based index, string register source. |
| `0x01ac` | `attrsets rObject,rIndex,rSource` | Register one-based index, string register source. |
| `0x01ad` | `attrsets rObject,index,"string"` | Literal one-based index, string constant source. |
| `0x01ae` | `attrsets rObject,rIndex,"string"` | Register one-based index, string constant source. |

### Operands And Semantics

Follows the [typed component contract](#typed-scalar-components): copies the
logical string bytes and string metrics into attribute `1..num_attributes` on
`rObject`, preserving the child's unrelated scalar, attribute, and object
metadata components.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the one-based index is outside `1..num_attributes`.

### Example

<!-- rxas-example name="attributes-attrsets" test="run" -->
```rxas
.globals=0

main() .locals=1
    setattrs r0,1
    attrsets r0,1,"widget"
    ret
```

### Related

`attrgets`, `attrseti`, `attrsetf`, `setattrs`.

## `checkinit`

Assert that a register is not marked as an uninitialized typed object.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x003a` | `checkinit rObject` | Continue when `rObject` is initialized; otherwise signal `OBJECT_NOT_INITIALIZED`. |

### Operands And Semantics

`rObject` is inspected without modification. Ordinary scalar and untyped values
are considered initialized; `checkinit` specifically detects the uninitialized
marker installed by `objuninit`.

### Signals

Raises trappable `OBJECT_NOT_INITIALIZED` when `rObject` carries the
uninitialized-object marker.

### Example

<!-- rxas-example name="object-checkinit" test="run" -->
```rxas
.globals=0

main() .locals=1
    objtype r0,"example.Widget"
    checkinit r0
    ret
```

### Related

`isinit`, `objuninit`, `objtype`.

## `checktype`

Assert that a runtime value matches a requested source type name.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0038` | `checktype rValue,"source.Type"` | Continue when `rValue` matches `"source.Type"`; otherwise signal `CONVERSION_ERROR`. |

### Operands And Semantics

The type descriptor is a string constant. Matching consults the runtime concrete
class and interface registry rather than comparing raw strings alone, and leaves
`rValue` unchanged.

### Signals

Raises trappable `CONVERSION_ERROR` on a type mismatch.

### Example

<!-- rxas-example name="object-checktype" test="run" -->
```rxas
.globals=0

main() .locals=1
    objtype r0,"example.Widget"
    checktype r0,"example.Widget"
    ret
```

### Related

`istype`, `typeof`, `objtype`.

## `getattrs`

Return an object's logical attribute count, optionally with an integer bias.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x009c` | `getattrs rCount,rObject` | Store the logical attribute count. |
| `0x009d` | `getattrs rCount,rObject,adjustment` | Store the count plus an integer literal. |

### Operands And Semantics

Only `rCount`'s integer payload is written. The object, attribute values,
links, and capacity are unchanged. The adjustment form is useful when adapting
between zero- and one-based source conventions.

### Signals

This instruction performs no bounds check and raises no signal; integer
addition follows the VM integer representation.

### Example

<!-- rxas-example name="attributes-getattrs" test="run" -->
```rxas
.globals=0

main() .locals=2
    setattrs r1,3
    getattrs r0,r1
    ret
```

### Related

`setattrs`, `minattrs`, `attrlink`.

## `isinit`

Test whether a register is free of the uninitialized-object marker.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x003b` | `isinit rResult,rValue` | Store integer `1` if `rValue` is initialized, else `0`. |

### Operands And Semantics

`rResult` is cleared and receives integer Boolean `1` when `rValue` is
initialized (including ordinary scalars and untyped values), or `0` when
`rValue` carries the marker set by `objuninit`. `rValue` is unchanged.

### Signals

This non-raising probe does not signal.

### Example

<!-- rxas-example name="object-isinit" test="run" -->
```rxas
.globals=0

main() .locals=2
    objuninit r1,"example.Widget"
    isinit r0,r1
    ret
```

### Related

`checkinit`, `objuninit`, `objtype`.

## `istype`

Probe whether a runtime value matches a requested source type name.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0037` | `istype rResult,rValue,"source.Type"` | Store integer `1` for a type match, else `0`. |

### Operands And Semantics

`rResult` is cleared and receives an integer Boolean. Matching consults runtime
concrete class and interface relationships. `rValue` is unchanged, and a
mismatch returns `0`.

### Signals

This non-raising probe does not signal for a type mismatch.

### Example

<!-- rxas-example name="object-istype" test="run" -->
```rxas
.globals=0

main() .locals=2
    objtype r1,"example.Widget"
    istype r0,r1,"example.Widget"
    ret
```

### Related

`checktype`, `typeof`, `objtype`.

## `link`

Rebind one local register number to another register's current storage.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x009a` | `link rLocal,rTarget` | Make `rLocal` a live alias of `rTarget`. |

### Operands And Semantics

The current frame's register-pointer entry for `rLocal` is replaced. All later
payload, attribute, flag, and reference operations through `rLocal`
affect the target storage. Links may be chained. `unlink rLocal` restores that
register number's original base storage, not a copy of the target value.
Returning or unwinding the frame on an uncaught signal drops its local links without copying or destroying aliased caller or object storage, and registers in surviving frames must keep valid bindings.

### Signals

This instruction performs no copy or allocation and does not signal.

### Example

<!-- rxas-example name="attributes-link" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,"base"
    load r1,"target"
    link r0,r1
    load r0,"changed"
    unlink r0
    ret
```

### Related

`unlink`, `reflink`, `attrlink`, `linkarg`.

## `linkarg`

Rebind a local register to argument storage in the current frame.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0128` | `linkarg rLocal,index` | Link to argument slot `index`. |
| `0x0129` | `linkarg rLocal,rBase,adjustment` | Link to slot `rBase + adjustment`. |

### Operands And Semantics

Argument storage follows the frame's global and local register regions; the VM
adds those region sizes internally. `rLocal` becomes a live alias and can later
be restored with `unlink`. The first form uses an integer literal; the dynamic
form uses an integer register plus a literal. The resulting index must be
nonnegative and name an available argument-region slot (`a0` or a supplied
`a1` and above). Negative values do not designate locals or globals, even if
the unchecked address calculation happens to reach one.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the computed argument index is negative or outside the current frame's
available argument region.

### Example

This complete example is assembly-tested only because executing `worker`
requires a caller-created argument frame.

<!-- rxas-example name="attributes-linkarg" test="assemble" -->
```rxas
.globals=0

main() .locals=0
    ret

worker() .locals=1
    linkarg r0,0
    unlink r0
    ret
```

### Related

`link`, `unlink`, `call`.

## `minattrs`

Ensure an object has at least a requested number of logical attributes without
shrinking an existing larger object.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00a2` | `minattrs rObject,rCount` | Use an integer register count. |
| `0x00a3` | `minattrs rObject,count` | Use an integer literal count. |
| `0x00a4` | `minattrs rObject,rBase,adjustment` | Require `rBase + adjustment`. |
| `0x00a5` | `minattrs rObject,base,adjustment` | Require the sum of two literals. |

### Operands And Semantics

If the requested count exceeds the logical count, new cleared, unlinked
attribute storage is appended. Otherwise the object is unchanged. Existing
attribute values and links are preserved.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the requested attribute count is negative or overflows attribute index
bounds. Allocation failure is fatal.

### Example

<!-- rxas-example name="attributes-minattrs" test="run" -->
```rxas
.globals=0

main() .locals=1
    setattrs r0,1
    minattrs r0,3
    ret
```

### Related

`setattrs`, `getattrs`, `attrlink`.

## `objtype`

Stamp a value with concrete runtime object type metadata and mark it
initialized.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0033` | `objtype rObject,"fully.qualified.Type"` | Set runtime concrete object type metadata on `rObject`. |

### Operands And Semantics

The type name is a string constant retained from the module constant pool.
Existing scalar, string, binary, decimal, attribute, reference, and public
status payloads remain intact, and any uninitialized-object marker on `rObject`
is cleared.

### Signals

This metadata update does not allocate or signal.

### Example

<!-- rxas-example name="object-objtype" test="run" -->
```rxas
.globals=0

main() .locals=1
    objtype r0,"example.Widget"
    checkinit r0
    ret
```

### Related

`objuninit`, `typeof`, `istype`, `checktype`, `checkinit`.

## `objuninit`

Reset a register to an empty typed object placeholder and mark it uninitialized.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0039` | `objuninit rObject,"fully.qualified.Type"` | Clear `rObject`, set its runtime type metadata, and mark it uninitialized. |

### Operands And Semantics

Unlike `objtype`, `objuninit` first clears existing payloads, attributes, flags,
references, and native payloads on `rObject`, then installs the constant-pool
type descriptor and sets the uninitialized-object marker.

### Signals

The instruction itself does not signal. A subsequent `checkinit` or
`resolvemethod` on `rObject` raises `OBJECT_NOT_INITIALIZED` until `objtype` or
object construction initializes it.

### Example

<!-- rxas-example name="object-objuninit" test="run" -->
```rxas
.globals=0

main() .locals=2
    objuninit r0,"example.Widget"
    isinit r1,r0
    ret
```

### Related

`objtype`, `isinit`, `checkinit`.

## `refcopy`

Copy the current value of referenced storage into a destination register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0095` | `refcopy rDst,rReference` | Copy the complete value targeted by `rReference` into `rDst`. |

### Operands And Semantics

`rReference` must hold a live reference value created by `refmake`. `rDst`
receives an independent full value copy (including nested attributes) and is not
aliased to subsequent target mutations. `rReference` and its target storage are
unchanged.

### Signals

Raises trappable `REFERENCE_INVALID` if `rReference` does not hold a live
reference target.

### Example

<!-- rxas-example name="reference-refcopy" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"value"
    refmake r0,r1
    refcopy r2,r0
    ret
```

### Related

`refmake`, `reflink`, `refvalid`, `refsame`, `refexpire`.

## `refexpire`

End the storage reference lifetime associated with a register's storage tree.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x012b` | `refexpire rStorage` | Expire references targeting `rStorage` (and its nested attributes). |

### Operands And Semantics

Invalidates any outstanding references targeting `rStorage` or its nested
attribute tree, and releases any reference payload held by `rStorage` itself.
Ordinary scalar/string/binary payloads, attributes, type metadata, and flags on
`rStorage` are not cleared. Compilers emit `refexpire` at lexical scope exit
before reusing local storage.

### Signals

This instruction does not signal. A later `refcopy` or `reflink` through an
expired reference raises `REFERENCE_INVALID`, while `refvalid` returns `0`.

### Example

<!-- rxas-example name="reference-refexpire" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,7
    refmake r0,r1
    refexpire r1
    refvalid r2,r0
    ret
```

### Related

`refmake`, `refvalid`, `refsame`, `refcopy`, `reflink`.

## `reflink`

Rebind a local register to the storage targeted by a live reference value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0096` | `reflink rLocal,rReference` | Make `rLocal` a live alias of `rReference`'s target storage. |

### Operands And Semantics

Replaces `rLocal`'s current frame register-pointer entry with the live target
storage of `rReference`. Subsequent reads and writes through `rLocal` mutate the
referenced storage directly until `unlink rLocal` restores `rLocal`'s
frame-owned base storage. `rReference` is unchanged.

### Signals

Raises trappable `REFERENCE_INVALID` when `rReference` does not name live
storage.

### Example

<!-- rxas-example name="reference-reflink" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"before"
    refmake r0,r1
    reflink r2,r0
    load r2,"after"
    unlink r2
    ret
```

### Related

`refmake`, `unlink`, `refcopy`, `refvalid`, `refexpire`.

## `refmake`

Create a first-class reference value tracking a register's currently bound
storage.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0094` | `refmake rReference,rSource` | Create a reference in `rReference` targeting `rSource` storage. |

### Operands And Semantics

Existing links on `rSource` are resolved first so the created reference names
the underlying storage cell currently bound to `rSource`. `rReference` is
cleared before receiving the reference payload. The target storage is marked for
lifetime tracking until its owning frame or `refexpire` ends that lifetime.

### Signals

Raises `FAILURE` if a reference identity cell cannot be allocated.

### Example

<!-- rxas-example name="reference-refmake" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"value"
    refmake r0,r1
    ret
```

### Related

`refcopy`, `reflink`, `refvalid`, `refsame`, `refexpire`.

## `refsame`

Compare the retained storage identity of two reference values without
dereferencing either operand.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00c3` | `refsame rResult,rLeft,rRight` | Store integer `1` when both references retain the same identity cell, otherwise `0`. |

### Operands And Semantics

The destination is cleared before receiving the Boolean. References created by
copying the same reference payload compare true, including after their common
target storage has expired. References to distinct storage compare false even
when the stored values are equal. A non-reference, cleared reference, or empty
reference has no identity and compares false. Neither operand is dereferenced
or modified; target validity is a separate `refvalid` question.

### Signals

This is a non-raising identity check and does not raise `REFERENCE_INVALID`.

### Example

<!-- rxas-example name="reference-refsame" test="run" -->
```rxas
.globals=0

main() .locals=4
    load r1,"value"
    refmake r0,r1
    copy r2,r0
    refsame r3,r0,r2
    ret
```

### Related

`refmake`, `refvalid`, `refcopy`, `refexpire`.

## `refvalid`

Probe whether a reference payload still names live storage.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0097` | `refvalid rResult,rReference` | Store integer `1` for a live reference, otherwise `0`. |

### Operands And Semantics

The destination is cleared before receiving the Boolean. A non-reference,
cleared reference, or reference whose target lifetime ended returns `0`.
`rReference` is unchanged.

### Signals

This is the non-raising validity check and does not raise `REFERENCE_INVALID`.

### Example

<!-- rxas-example name="reference-refvalid" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"value"
    refmake r0,r1
    refvalid r2,r0
    ret
```

### Related

`refmake`, `refcopy`, `reflink`, `refsame`, `refexpire`.

## `resolvefactory`

Resolve the best registered interface factory procedure for a descriptor and
contiguous argument block.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0035` | `resolvefactory rProcedure,"descriptor",rCount` | Resolve factory procedure pointer into `rProcedure.int`. |

### Operands And Semantics

`"descriptor"` is a string constant naming the factory signature descriptor.
`rCount.int` holds the argument count and the candidate argument values occupy
the consecutive registers immediately after `rCount`. Registered implementations
score those values; nonpositive matches are rejected and the highest score wins
(ties break deterministically by fully qualified class name). On success,
`rProcedure` is cleared and its integer payload receives the opaque runtime
procedure pointer for `dcall`. `rCount` and the argument registers are
unchanged.

### Signals

Raises `FUNCTION_NOT_FOUND` when no registered factory matches, or `FAILURE` if
resolver diagnostics cannot be allocated.

### Example

<!-- rxas-example name="object-resolvefactory" test="assemble" -->
```rxas
.globals=0

main() .locals=2
    load r1,0
    resolvefactory r0,"rxsig1|example.Factory.create|.example.Factory|",r1
    ret
```

### Related

`resolvemethod`, `dcall`, `call`.

## `resolvemethod`

Resolve a concrete method procedure pointer from an object's runtime class
metadata and a method descriptor.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0034` | `resolvemethod rProcedure,rObject,"descriptor"` | Resolve concrete method procedure pointer into `rProcedure.int`. |

### Operands And Semantics

Combines `rObject`'s runtime class metadata with the constant method
`"descriptor"`. On success, `rProcedure` is cleared and its integer payload
receives the opaque runtime procedure pointer suitable for `dcall`. `rObject`,
its attributes, and its flags remain unchanged.

### Signals

Raises `OBJECT_NOT_INITIALIZED` for an object marked uninitialized by
`objuninit`, `FUNCTION_NOT_FOUND` when `rObject` has no concrete runtime class
or the class does not implement `"descriptor"`, and `FAILURE` on diagnostic
allocation failure.

### Example

<!-- rxas-example name="object-resolvemethod" test="assemble" -->
```rxas
.globals=0

main() .locals=2
    objtype r1,"example.Widget"
    resolvemethod r0,r1,"rxsig1|method|.unknown|"
    ret
```

### Related

`resolvefactory`, `dcall`, `objtype`, `checkinit`.

## `setattrs`

Set an object's exact logical attribute count.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x009e` | `setattrs rObject,rCount` | Use an integer register count. |
| `0x009f` | `setattrs rObject,count` | Use an integer literal count. |
| `0x00a0` | `setattrs rObject,rBase,adjustment` | Set the count to a register plus a literal. |
| `0x00a1` | `setattrs rObject,base,adjustment` | Set the count to two literals' sum. |

### Operands And Semantics

Growth appends cleared, unlinked attribute storage. Shrink resets removed
values, restores their base storage bindings, invalidates references to that
removed child storage, and may trim excess private capacity. Surviving
attributes retain their values and bindings.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when the requested attribute count is negative or overflows attribute index
bounds. Allocation failure is fatal.

### Example

<!-- rxas-example name="attributes-setattrs" test="run" -->
```rxas
.globals=0

main() .locals=1
    setattrs r0,3
    ret
```

### Related

`minattrs`, `getattrs`, `attrins`, `attrdel`.

## `stemget`

Read one string key from the private native stem representation.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0190` | `stemget rDst,rStem,rKey` | Copy the key's current value or the current default into `rDst`. |

### Operands And Semantics

`rStem` owns a private versioned hash-table representation. A receiver with no
binary payload is initialized lazily. `rKey` is hashed and compared as exact
UTF-8 bytes; the key and stem are not modified. A stored entry from an older
default generation reads as the current default until that key is written
again. Destination replacement is allocation-failure atomic.

### Signals

Raises `UNICODE_ERROR` for an invalid key, `FAILURE` for allocation failure,
capacity overflow, or corrupt private metadata.

### Example

<!-- rxas-example name="stem-stemget" test="run" -->
```rxas
.globals=0

main() .locals=4
    steminit r0
    load r1,"answer"
    load r2,"42"
    stemset r0,r1,r2
    stemget r3,r0,r1
    ret
```

### Related

`stemget2`, `stemset`, `stemreset`.

## `stemget2`

Read a two-segment key without materializing the joined key on the lookup path.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0193` | `stemget2 rDst,rStem,rLeft,rRight` | Read `rLeft || "." || rRight`. |

### Operands And Semantics

The VM streams both UTF-8 byte sequences and the single separator through the
same hash and equality contract as a materialized key. Hit and miss paths do
not allocate a key string. The logical key is therefore exactly equivalent to
one passed to `stemget`, including empty left or right segments.

### Signals

Raises `UNICODE_ERROR` for either invalid segment and the same `FAILURE`
conditions as `stemget`.

### Example

<!-- rxas-example name="stem-stemget2" test="run" -->
```rxas
.globals=0

main() .locals=5
    steminit r0
    load r1,"left"
    load r2,"right"
    load r3,"value"
    stemset2 r0,r1,r2,r3
    stemget2 r4,r0,r1,r2
    ret
```

### Related

`stemget`, `stemset2`.

## `steminit`

Initialize an empty receiver for native stem operations.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x018f` | `steminit rStem` | Create an empty generation-zero native stem. |

### Operands And Semantics

The receiver's ordinary VM-owned binary payload holds the private
little-endian header, 256 bucket heads, and fixed-width entry metadata. Three
ordinary VM attribute values own insertion-ordered keys, insertion-ordered
values, and the current default. These bytes are process-local value state,
not a serialized module section or public ABI. Initializing a receiver that already has a
binary payload is corruption rather than a reset.

### Signals

Raises `FAILURE` if the receiver already has binary state or if initial binary
or attribute storage cannot be allocated.

### Example

<!-- rxas-example name="stem-steminit" test="run" -->
```rxas
.globals=0

main() .locals=2
    steminit r0
    stemsize r1,r0
    ret
```

### Related

`stemget`, `stemset`, `stemreset`, `stemsize`.

## `stemkeyat`

Return a stored key by insertion-order position.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0196` | `stemkeyat rDst,rStem,rIndex` | Copy the one-based key at `rIndex`. |

### Operands And Semantics

Indexes are one-based and stable across default resets and existing-key
updates. Keys are added only after an absent lookup is proved, so a failed
insertion does not create an observable position. The destination receives a
string copy; the stem is unchanged.

### Signals

Raises `INVALID_ARGUMENTS` outside `1..stemsize`, or `FAILURE` for allocation
failure or corrupt private metadata.

### Example

<!-- rxas-example name="stem-stemkeyat" test="run" -->
```rxas
.globals=0

main() .locals=5
    steminit r0
    load r1,"first"
    load r2,"value"
    stemset r0,r1,r2
    load r3,1
    stemkeyat r4,r0,r3
    ret
```

### Related

`stemsize`, `stemvalueat`.

## `stemreset`

Replace a stem's default value in constant time.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0192` | `stemreset rStem,rDefault` | Copy the default and advance the generation. |

### Operands And Semantics

Reset scans no entries. It copies `rDefault`, then increments the receiver's
64-bit generation. Existing keys remain in insertion order but read as the new
default until individually rewritten in the new generation. The default and
generation are unchanged if allocation fails; generation wrap is rejected.

### Signals

Raises `UNICODE_ERROR` for an invalid default string and `FAILURE` for
allocation failure, generation overflow, or corrupt private metadata.

### Example

<!-- rxas-example name="stem-stemreset" test="run" -->
```rxas
.globals=0

main() .locals=3
    steminit r0
    load r1,"missing"
    stemreset r0,r1
    load r2,"key"
    stemget r2,r0,r2
    ret
```

### Related

`stemget`, `stemset`, `stemvalueat`.

## `stemset`

Insert or update one string key in a native stem.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0191` | `stemset rStem,rKey,rValue` | Set `rStem[rKey]` to `rValue`. |

### Operands And Semantics

An existing key is traversed once, its value is replaced, and its entry is
stamped with the current generation. An absent key is materialized once and
appended to insertion order after lookup. Key, value, receiver, and linked
storage aliases retain ordinary VM value semantics. Allocation failures leave
the logical entry count, bucket chains, values, and generation unchanged;
successfully reserved private capacity may remain available for retry.

### Signals

Raises `UNICODE_ERROR` for an invalid key or value and `FAILURE` for allocation
failure, capacity overflow, or corrupt private metadata.

### Example

<!-- rxas-example name="stem-stemset" test="run" -->
```rxas
.globals=0

main() .locals=3
    steminit r0
    load r1,"key"
    load r2,"value"
    stemset r0,r1,r2
    ret
```

### Related

`stemget`, `stemset2`, `stemreset`.

## `stemset2`

Insert or update a two-segment key with a streamed lookup.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0194` | `stemset2 rStem,rLeft,rRight,rValue` | Set `rStem[rLeft || "." || rRight]`. |

### Operands And Semantics

Hashing and equality stream the two segments plus one separator. Existing-key
updates allocate no joined key. A new insertion materializes the canonical
joined key exactly once after absence is proved and otherwise follows
`stemset` generation, ordering, alias, and failure-atomicity rules.

### Signals

Raises `UNICODE_ERROR` for either segment or the value and the same `FAILURE`
conditions as `stemset`.

### Example

<!-- rxas-example name="stem-stemset2" test="run" -->
```rxas
.globals=0

main() .locals=4
    steminit r0
    load r1,"left"
    load r2,"right"
    load r3,"value"
    stemset2 r0,r1,r2,r3
    ret
```

### Related

`stemget2`, `stemset`.

## `stemsize`

Return the number of stored keys in a native stem.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0195` | `stemsize rCount,rStem` | Store the insertion-order entry count. |

### Operands And Semantics

The count includes entries from earlier default generations because their keys
remain stored and extractable. Default resets and existing-key updates do not
change it. An empty receiver is initialized lazily and returns zero.

### Signals

Raises `FAILURE` for initial allocation failure or corrupt private metadata.

### Example

<!-- rxas-example name="stem-stemsize" test="run" -->
```rxas
.globals=0

main() .locals=2
    steminit r0
    stemsize r1,r0
    ret
```

### Related

`stemkeyat`, `stemvalueat`.

## `stemvalueat`

Return a value by insertion-order position with generation-aware defaulting.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0197` | `stemvalueat rDst,rStem,rIndex` | Copy the one-based entry value. |

### Operands And Semantics

For an entry written in the current generation, the destination receives its
stored value. An older entry receives the current default, matching `stemget`
for the corresponding key. Extraction does not update the entry generation or
otherwise mutate the stem.

### Signals

Raises `INVALID_ARGUMENTS` outside `1..stemsize`, or `FAILURE` for allocation
failure or corrupt private metadata.

### Example

<!-- rxas-example name="stem-stemvalueat" test="run" -->
```rxas
.globals=0

main() .locals=5
    steminit r0
    load r1,"first"
    load r2,"value"
    stemset r0,r1,r2
    load r3,1
    stemvalueat r4,r0,r3
    ret
```

### Related

`stemget`, `stemkeyat`, `stemreset`, `stemsize`.

## `typeof`

Resolve the canonical source type name of a runtime value into a string
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0036` | `typeof rTypeName,rValue` | Store the canonical source type spelling of `rValue` in `rTypeName`. |

### Operands And Semantics

Converts `rValue`'s runtime class metadata to its canonical source type
spelling; values without concrete object metadata return `".object"`.
`rTypeName` is cleared and receives the string result, while `rValue` is
unchanged.

### Signals

Raises `FAILURE` if the destination string cannot be allocated.

### Example

<!-- rxas-example name="object-typeof" test="run" -->
```rxas
.globals=0

main() .locals=2
    objtype r1,"example.Widget"
    typeof r0,r1
    ret
```

### Related

`istype`, `checktype`, `objtype`.

## `unlink`

Restore a local register number's original base storage binding.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x009b` | `unlink rLocal` | Replace the live binding with the frame's base pointer. |

### Operands And Semantics

The value in aliased target storage is not copied into the restored local.
Instead, `rLocal` again exposes the storage allocated for that register when
the frame was created. Calling `unlink` on an already unlinked local simply
reassigns the same base pointer.
A `ret` or signal that unwinds the frame discards its remaining local links without copying or destroying aliased caller or object storage, while registers in each surviving frame must still have valid bindings.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="attributes-unlink" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,"base"
    load r1,"target"
    link r0,r1
    unlink r0
    ret
```

### Related

`link`, `reflink`, `attrlink`, `linkarg`.
