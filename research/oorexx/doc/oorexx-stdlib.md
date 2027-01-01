# Level O (`ooRexx`) Clean-Room Standard Library Reference

Every built-in class in Level O (`stdlib/`) is a **100% original clean-room pure-Rexx implementation** authored under cREXX's MIT license from ANSI X3.274-1996, cREXX's [`LC-UNICODE`](../../../compiler/docs/levelc_unicode_and_streams.md) contract, and publicly documented ooRexx 5.x specifications. Zero CPL-1.0 upstream code is used.

All classes documented below live in `.ENVIRONMENT` (Tier 4 of `.symbol` resolution) except optional `::REQUIRES` packages noted in §5 (`json.cls` and `rxmath`).

---

## 1. Tier 1 — Metamodel & Core Value Classes

### 1.1 `.Object`
Root of the class hierarchy (`Object~superClasses` is empty; `Object~class == .Class`).

| Category | Methods |
| --- | --- |
| Lifecycle & construction | `new` (class), `enhanced(methodsDir [, arg1, ...])` (class), `init`, `copy` (shallow OVP + payload clone), `uninit` (optional finalizer; invoked at safe clause checkpoints) |
| Identity & equality | `identityHash` (immutable monotonic integer `.String`), `hashCode` (defaults to `identityHash`), `==`, `\==` (strict object identity on `slot > 0`; exact character equality on `.String`), `=`, `\=`, `<>` (defaults to `==` / `\==` unless overridden) |
| Type & reflection | `class`, `isA(cls)` / `isInstanceOf(cls)`, `hasMethod(name)`, `instanceMethod(name)`, `instanceMethods([cls])` (returns `.Supplier`), `objectName`, `objectName=`, `defaultName` (`'The <Name> class'` or `'a <Name>'` / `'an <Name>'`) |
| Dynamic instance methods | `setMethod(name, methodOrSrc [, 'FLOAT'\|'OBJECT'])` (protected/private), `unsetMethod(name)` (protected/private), `run(method [, 'INDIVIDUAL'\|'ARRAY', args...])` (protected/private) |
| Conversion & formatting | `string` (defaults to `objectName` or `defaultName`), `makeString` (not defined on `.Object` — triggers `NOSTRING` unless subclass implements `makeString`!), `makeArray` (not defined on `.Object`), `request(classId)` (looks up `'MAKE' || classId~upper` if `self` is not already of that class, returning `.nil` when absent), `'||'(rhs)`, `' '(rhs)` |
| Dynamic dispatch | `send(msgName [, args...])`, `sendWith(msgName, argsArray)`, `start(msgName [, args...])` & `startWith(msgName, argsArray)` (spawn asynchronous `rxfiber` activity returning a running `.Message`) |

### 1.2 `.Class` (`SUBCLASS Object METACLASS Class`)
First-class descriptor for every built-in and user-defined class.

| Category | Methods |
| --- | --- |
| Instantiation & subclassing | `new([args...])`, `enhanced(methodsDir [, args...])`, `subclass(id [, metaClass, methodsDir])`, `mixinClass(id [, metaClass, methodsDir])`, `activate` (Phase 9 hook) |
| Hierarchy & MRO | `id`, `baseClass`, `metaClass`, `superClass`, `superClasses` (`.Array`), `subClasses` (`.Array`), `isSubclassOf(cls)` (`subclassOf`), `isMetaClass`, `isAbstract`, `queryMixinClass`, `inherit(mixinCls [, posCls])`, `uninherit(mixinCls)` |
| Method management | `define(name [, methodOrSrc])`, `defineMethods(dir)`, `delete(name)`, `method(name)`, `methods([cls])` (returns `.Supplier`) |
| Package & metadata | `package`, `annotations` (`.StringTable`), `annotation(key)`, `defaultName`, `==`, `\==`, `=`, `\=`, `hashCode` |

### 1.3 `.Method` (`SUBCLASS Object`)
Compiled or dynamically parsed executable method body.

- **Class methods:** `new(name, sourceStringOrArray [, scope])`, `newFile(filename [, scope])`, `loadExternalMethod(name, descriptor)` (Stage 1 fails closed on C++ external libraries; see [oorexx-conformance.md](oorexx-conformance.md)).
- **Instance methods:** `source` (1-based `.Array` of source lines), `package`, `isGuarded`, `isPrivate`, `isProtected`, `isPackage`, `isAbstract`, `isAttribute`, `isConstant`, `setGuarded`, `setUnguarded`, `setPrivate`, `setProtected`, `setSecurityManager`, `annotations`, `annotation(key)`.

### 1.4 `.Routine` (`SUBCLASS Object`)
Standalone callable procedure not bound to an object receiver.

- **Class methods:** `new(name, sourceStringOrArray [, scope])`, `newFile(filename)`.
- **Instance methods:** `call([arg1, ...])`, `callWith(argsArray)`, `source` (`.Array`), `package`, `annotations`, `annotation(key)`.

### 1.5 `.Package` (`SUBCLASS Object`)
Represents a loaded `.rex` or `.cls` compilation unit and its 9-phase environment.

- **Class methods:** `new(name [, sourceStringOrArray])`.
- **Instance methods:** `name`, `source` (`.Array`), `sourceLine(n)`, `sourceSize`, `digits`, `form`, `fuzz`, `trace`, `main` (`.Routine`), `classes`, `publicClasses`, `importedClasses`, `routines`, `publicRoutines`, `importedRoutines`, `importedPackages` (`.Array`), `resources` (`.StringTable`), `resource(name)` (`.Array`), `namespaces` (`.StringTable`), `annotations`, `annotation(key)`, `findClass(name)`, `findRoutine(name)`, `findProgram(name)`, `addPackage(pkg [, namespace])`, `addClass(name, cls)`, `addPublicClass(name, cls)`, `addRoutine(name, rtn)`, `addPublicRoutine(name, rtn)`, `loadPackage(name [, source])`.

### 1.6 `.RexxContext` (`.context`)
Live activation introspection handle created on demand via `.context`.

- **Methods:** `args` (`.Array` preserving omitted indices), `executable` (`.Method` or `.Routine`), `name`, `package`, `variables` (`.StringTable` snapshot of active local/exposed variables), `digits`, `form`, `fuzz`, `condition` (`CONDITION('O')` or `.nil`), `line` (current clause line), `rs`, `stackFrames` (`.List` of `.StackFrame` descriptors with `executable`, `line`, `name`, `target`, `traceLine`, `type`, `arguments`), `parentContext`, `thread` (1-based `OoActivity` ID of the fiber that captured `.context`; `1` on the main activity, `> 1` on spawned `REPLY` / `~start` / timer activities).

### 1.7 `.String` (`SUBCLASS Object INHERIT Comparable`)
Unboxed (`slot == 0`) UTF-8 internal / 1-based UTF-32 codepoint character & decimal numeric type.

- **Class constants & factories:** `new(str)`, `nl` (`'0A'x`), `cr` (`'0D'x`), `tab` (`'09'x`), `null` (`''`), `alnum`, `alpha`, `blank`, `cntrl`, `digit`, `graph`, `lower`, `print`, `punct`, `space`, `upper`, `xdigit`.
- **Codepoint & substring operations:** `length`, `substr(n [, len, pad])`, `subchar(n)`, `'[]'(n [, len])`, `left(len [, pad])`, `right(len [, pad])`, `center`/`centre(len [, pad])`, `pos(needle [, start, len])`, `lastPos(needle [, start, len])`, `caselessPos`, `caselessLastPos`, `index`, `insert(new [, n, len, pad])`, `overlay(new [, n, len, pad])`, `delstr(n [, len])`, `replaceAt(new, n [, len, pad])`, `reverse`, `strip([opt, char])`, `Copies(n)`, `space([n, pad])`, `translate([tableo, tablei, pad, pos, len])`, `changeStr(needle, new [, count])`, `caselessChangeStr`, `countStr(needle)`, `caselessCountStr`, `abbrev(info [, len])`, `caselessAbbrev`, `verify(ref [, opt, start, len])`, `match(start, other [, n, len])`, `caselessMatch`, `matchChar(n, chars)`, `caselessMatchChar`, `makeString` (returns `self`), `makeArray([sep])`.
- **Word operations (`LC-UNICODE` whitespace):** `words`, `word(n)`, `wordIndex(n)`, `wordLength(n)`, `wordPos(phrase [, start])`, `caselessWordPos`, `subWord(n [, count])`, `delWord(n [, count])`.
- **Casing:** `upper([n, len])` and `lower([n, len])` (apply `LC-UNICODE` 1-to-1 Latin-1 domain-closed rule; see §2.5 for full Unicode 17.0.0 extensions `toFullUpper`, `toFullLower`, `toCasefold`).
- **Numeric & comparison operations:** `+`, `-`, `*`, `/`, `%`, `//`, `**`, `abs`, `sign`, `max`, `min`, `trunc`, `format`, `floor`, `ceiling`, `round`, `=`, `\=`, `<>`, `>`, `<`, `>=`, `<=`, `==`, `\==`, `>>`, `<<`, `>>=`, `<<=`, `compare(other [, pad])`, `caselessCompare`, `equals`, `caselessEquals`, `compareTo`, `caselessCompareTo`, `dataType([type])`.
- **`U+0000..U+00FF` Byte-Ordinal & Radix operations (raise `SYNTAX 23.1` if any codepoint `> U+00FF`):** `c2d([n])`, `c2x`, `d2c([n])`, `d2x([n])`, `x2b`, `x2c`, `x2d([n])`, `b2x`, `bitAnd([other, pad])`, `bitOr([other, pad])`, `bitXor([other, pad])`, `encodeBase64`, `decodeBase64`.
- **Level O Unicode & Byte extensions on `.String`:** `codepoint(n)` (integer scalar `0..1114111`), `codepoints` (`.Array` of integers), `graphemes` (returns `.Graphemes`), `encode([codec, replacement])` (returns `.Bytes`, default `'UTF-8'`), `toNFC`, `toNFD`, `toNFKC`, `toNFKD`, `isNFC`, `isNFD`, `isNFKC`, `isNFKD`, `toFullUpper`, `toFullLower`, `toCasefold`.

### 1.8 `.MutableBuffer` (`SUBCLASS Object`)
In-place growable UTF-8 / 1-based UTF-32 codepoint buffer avoiding intermediate copies.

- **Methods:** `new([string, bufferSize])`, `string`, `makeString`, `length`, `getBufferSize`, `setBufferSize(n)`, `append(str, ...)`, `insert(str [, n, len, pad])`, `overlay(str [, n, len, pad])`, `replaceAt(str, n [, len, pad])`, `delete(n [, len])` (`delstr`), `substr(n [, len, pad])`, `subchar(n)`, `'[]'(n [, len])`, `pos`, `lastPos`, `caselessPos`, `caselessLastPos`, `changeStr`, `caselessChangeStr`, `countStr`, `caselessCountStr`, `upper([n, len])`, `lower([n, len])`, `translate`, `space`, `strip([opt, char])`, `verify`, `match`, `caselessMatch`, `matchChar`, `caselessMatchChar`, `words`, `word`, `wordIndex`, `wordLength`, `wordPos`, `caselessWordPos`, `subWord`, `delWord`, `makeArray([sep])`.

### 1.9 `.Stem` (`SUBCLASS Object INHERIT MapCollection`)
Backing object for Rexx stem (`s.`) and compound (`s.a.b`) variables.

- **Methods:** `new([defaultVal])`, `value` (returns current stem default value), `'[]'(t1, ...)` / `at`, `'[]='(val, t1, ...)` / `put`, `hasIndex(t1, ...)`, `remove(t1, ...)`, `items`, `isEmpty`, `empty`, `allIndexes` (`.Array`), `allItems` (`.Array`), `index(item)`, `hasItem(item)`, `removeItem(item)`, `supplier` (`.Supplier`), `makeArray` (sorted/enumerated tail array), `toDirectory`, `request(clsId)`, `unknown(msgName, args)` (forwards collection/default operations per ooRexx `.Stem` delegation).

### 1.10 `.Supplier` (`SUBCLASS Object`)
Snapshot cursor enumerating `(index, item)` pairs over any collection.

- **Methods:** `new(itemsArray, indexesArray)`, `available` (`.true`/`.false`), `index` (raises `SYNTAX 93.937` when exhausted), `item` (raises `SYNTAX 93.937` when exhausted), `next`, `allIndexes`, `allItems`, `supplier` (returns `self`).

### 1.11 `.NilObject` (`.nil`)
Unique singleton representing absence of an object (`SLOT_NIL`).

- Does **not** define `makeString`, so passing `.nil` where a string is required raises `NOSTRING` (trappable via `SIGNAL ON NOSTRING`, or yielding `'The NIL object'` via `.nil~string`). `.nil == .nil` is `.true`.

### 1.12 `.VariableReference` (`SUBCLASS Object`)
First-class alias to a caller's local or OVP variable created by prefix `>var`.

- **Methods:** `name` (variable name `.String`), `value` (current `OoRef`), `value=(newRef)` (writes directly to the referenced slot), `request(clsId)`, `unknown(msgName, args)` (delegates messages directly to the referenced variable's current `value`).

---

## 2. Unicode 17.0.0 & Binary Byte Classes (`LC-UNICODE`)

Backed directly by cREXX's shared `bin/rxunicode-core.rxbin` (Unicode 17.0.0; [`CREXX_UNICODE.md`](../../../docs/ai-context/CREXX_UNICODE.md)):

### 2.1 `.Unicode`
Stateless class-method facade over all 23 `rxunicode-core` algorithms plus codepoint converters:

| Family | Class Methods on `.Unicode` |
| --- | --- |
| Version & scalars | `version` (`'17.0.0'`), `fromCodepoint(int, ...)` (validates `0..0x10FFFF` excluding surrogates `D800..DFFF`; raises `SYNTAX 23.1` on invalid scalar), `codepoint(str [, index])` |
| Normalization | `toNFC(s)`, `toNFD(s)`, `toNFKC(s)`, `toNFKD(s)`, `isNFC(s)`, `isNFD(s)`, `isNFKC(s)`, `isNFKD(s)` |
| Full casing | `toUppercase(s)`, `toLowercase(s)` (full multi-scalar mappings + `Final_Sigma`, e.g. `'ß' -> 'SS'`, `'ÿ' -> 'Ÿ'`) |
| Case folding | `toCasefold(s)` (full `C+F`), `toSimpleCasefold(s)` (`C+S`), `toTurkicCasefold(s)`, `toTurkicSimpleCasefold(s)` |
| Extended graphemes | `graphemeCount(s)`, `graphemeSubstr(s, pos [, len, pad])`, `graphemePos(needle, haystack [, start])`, `graphemeReverse(s)` |
| Codecs | `encode(str [, codec, replacementOrdinals])` -> `00..FF` ordinal `.String`, `decode(ordinalsOrBytes [, codec, replacementText])` -> `.String`, `isDecodable(ordinalsOrBytes [, codec])`, `isEncodingSupported(codec)` |

### 2.2 `.Graphemes` & `.GraphemeSupplier`
Explicit 1-based UAX #29 (revision 47, rules GB3–GB999 including ZWJ emoji sequences, Regional Indicator flags, and Indic conjuncts) grapheme cluster view over a `.String`.

- **`.Graphemes` methods:** `new(str)`, `string` (underlying `.String`), `items` / `length` (grapheme cluster count), `'[]'(n [, len])` / `at(n)`, `substr(n [, len, pad])`, `pos(needle [, start])`, `reverse` (returns `.String` with grapheme clusters reversed intact), `makeArray` (1-based `.Array` of cluster `.String`s), `supplier` (returns `.GraphemeSupplier`).
- **`.GraphemeSupplier` (`SUBCLASS Supplier`):** `available`, `index` (1-based cluster number), `item` (cluster `.String`), `next`.

### 2.3 `.Bytes` & `.MutableBytes`
Dedicated binary octet types keeping arbitrary raw bytes cleanly separated from UTF-32 `.String` text:

- **`.Bytes` (immutable octet sequence):**
  - **Factories:** `new(ordinalStr)`, `of(b1, b2, ...)` (integers `0..255`), `fromHex(hexStr)`, `fromBase64(b64Str)`, `fromOrdinalString(str)` (raises `SYNTAX 23.1` if any char `> U+00FF`).
  - **Inspection & slicing:** `length` / `size` (octet count), `'[]'(i)` / `byteAt(i)` (1-based integer `0..255`), `slice(start [, len])` / `substr(start [, len, padByte])` (returns `.Bytes`), `pos(subBytes [, start])`.
  - **Conversions & bitwise:** `toHex`, `toBase64`, `toOrdinalString` (`U+0000..U+00FF` `.String`), `decode([codec, replacementText])` (default `'UTF-8'`, raises `SYNTAX 23.1` on malformed bytes when `replacementText` is omitted), `'||'(otherBytes)`, `==`, `\==`, `=`, `\=`, `hashCode`, `bitAnd(other [, padByte])`, `bitOr`, `bitXor`, `toMutableBytes`.
- **`.MutableBytes` (in-place growable octet buffer):**
  - `new([initialBytesOrCapacity])`, `length`, `'[]'(i)`, `'[]='(byteVal, i)` / `setByte(i, byteVal)`, `append(bytesOrInt, ...)`, `replaceAt(bytes, start [, len])`, `delete(start [, len])`, `clear`, `toBytes` / `freeze` (returns immutable `.Bytes`), `toHex`, `decode([codec, replacementText])`.

### 2.4 `.Encoding`
First-class codec descriptor over the 11 `rxunicode-core` encodings (`UTF-8`, `UTF-16LE`, `UTF-16BE`, `UTF-32LE`, `UTF-32BE`, `US-ASCII`, `ISO-8859-1`, `Windows-1252`, `IBM437`, `IBM850`, `IBM1047`):

- **Class methods:** `forName(name)` (returns canonical `.Encoding` instance or raises `SYNTAX 93.900`), `isSupported(name)`, `supportedEncodings` (`.Array`), `utf8`, `latin1`, `ascii`, `windows1252`, `ibm1047`.
- **Instance methods:** `name` (canonical codec name), `encode(str [, replacementBytes])` (returns `.Bytes`), `encodeToOrdinals(str [, replacementOrdinals])` (returns `00..FF` `.String`), `decode(bytesOrOrdinals [, replacementText])` (returns `.String`), `isDecodable(bytesOrOrdinals)`.

---

## 3. Tier 2 — Collection Hierarchy

### 3.1 Collection Mixin Classes
- **`.Collection` (`MIXINCLASS Object`):** `at`, `'[]'`, `put`, `'[]='`, `index`, `allIndexes`, `allItems`, `hasIndex`, `hasItem`, `items`, `isEmpty`, `supplier`, `makeArray`.
- **`.MapCollection` (`MIXINCLASS Collection`):** `putAll(coll)`, `equivalent(other)`, `disjoint(other)`, `subset(other)`, `union(other)`, `intersection(other)`, `difference(other)`, `xor(other)`.
- **`.OrderedCollection` (`MIXINCLASS Collection`):** `append(item)`, `appendAll(coll)`, `insert(item [, idx])`, `delete(idx)`, `first`, `last`, `firstItem`, `lastItem`, `next(idx)`, `previous(idx)`, `section(start [, items])`, `stableSort`, `stableSortWith(comp)`, `sort`, `sortWith(comp)`.
- **`.SetCollection` (`MIXINCLASS MapCollection`):** Set-algebra specialization for `.Set` and `.Bag`.

### 3.2 Concrete Tier 2 Collection Classes

| Class | Key / Index Semantics & Key Methods |
| --- | --- |
| **`.Array`** | **1-D and multi-dimensional sparse arrays** (`SUBCLASS Object INHERIT OrderedCollection`). `new([d1, d2, ...])`, `of(e1, ...)` (preserves omitted sparse holes like `.Array~of('a', , 'c')` where `items == 2` and `size == 3`!), `'[]'(i1, ...)`, `'[]='(val, i1, ...)`, `at`, `put`, `hasIndex`, `remove`, `items` (populated count), `size` (capacity/span), `dimension([n])`, `dimensions` (`.Array`), `first`, `last`, `next`, `previous`, `append`, `appendAll`, `insert`, `delete`, `section`, `fill(val)`, `empty`, `isEmpty`, `allIndexes`, `allItems`, `index`, `hasItem`, `removeItem`, `toString([format, sep])` / `makeString`, `sort`, `sortWith(comparator)`, `stableSort`, `stableSortWith(comparator)`, `supplier`. |
| **`.List`** | Doubly-linked sequence with stable opaque integer cursor indices (`of(...)`, `new`, `insert(item [, index])` where `.nil` inserts at head and omitted appends at tail, `append`, `first`, `last`, `firstItem`, `lastItem`, `next`, `previous`, `at`/`[]`, `put`/`[]=`, `remove`/`delete`, `section`, `items`, `empty`, `isEmpty`, `allIndexes`, `allItems`, `supplier`, `makeArray`). |
| **`.Queue`** | 1-based dense dynamic deque (`of(...)`, `new`, `push(item)` [LIFO head], `queue(item)`/`append(item)` [FIFO tail], `pull` [removes head or `.nil`], `peek` [head or `.nil`], `insert`, `delete`/`remove`, `at`/`[]`, `put`/`[]=`, `items`, `empty`, `isEmpty`, `makeArray`, `supplier`). |
| **`.CircularQueue`** | Fixed-capacity ring buffer (`SUBCLASS Queue`): `new(capacity)`, `of(e1, ...)`, `size` (capacity), `resize(newCap [, 'F'\|'L'])`, `push`, `queue`, `makeArray(['F'\|'L'])`, `supplier(['F'\|'L'])`, `string([sep, 'F'\|'L'])`. |
| **`.Directory`** | `.String`-keyed map (`SUBCLASS Object INHERIT MapCollection`): `new`, `of` / `[]`, `[]=`, `at`, `put`, `hasIndex`, `remove`, `entry(name)` / `setEntry(name, val)` / `hasEntry(name)` / `removeEntry(name)` (**uppercases** `name`), `unknown(msgName, args)` (`dir~foo` reads `dir~entry('FOO')`, `dir~foo = v` calls `dir~setEntry('FOO', v)`), `items`, `empty`, `isEmpty`, `allIndexes`, `allItems`, `index`, `hasItem`, `removeItem`, `putAll`, `union`, `intersection`, `difference`, `xor`, `subset`, `supplier`. *(Note: `Directory~setMethod` fails closed in Stage 1; see [oorexx-conformance.md](oorexx-conformance.md).)* |
| **`.StringTable`** | Fast `.String`-keyed map without `setMethod` hook (`SUBCLASS Object INHERIT MapCollection`): exact identical mapping, `entry`/`setEntry`, `unknown` (`st~prop` / `st~prop = v`), and set-algebra methods as `.Directory`. |
| **`.Table`** | General `OoRef`-keyed hash map using `key~hashCode` and `key1 = key2` (`new`, `[]`, `[]=`, `at`, `put`, `hasIndex`, `remove`, `items`, `empty`, `isEmpty`, `allIndexes`, `allItems`, `index`, `hasItem`, `removeItem`, `putAll`, `union`, `intersection`, `difference`, `xor`, `subset`, `supplier`). |
| **`.IdentityTable`** | Object-identity hash map using monotonic `OoRef.id_hash` and strict `key1 == key2` (supports arbitrary mutable objects and unboxed scalars as stable keys). |
| **`.Relation`** | Multi-valued multimap (`SUBCLASS Table`): allows multiple `(index, item)` pairs under the same key (`put(item, index)`, `'[]='(item, index)`, `at`/`[]` [returns one matching item], `allAt(index)` [returns `.Array` of all items at `index`], `items([index])`, `hasIndex`, `hasItem(item [, index])`, `index(item)`, `allIndex(item)`, `remove(index)` [removes one], `removeAll(index)`, `removeItem(item [, index])`, `supplier([index])`, `union`, `intersection`, `difference`, `xor`, `subset`). |
| **`.Set`** | Unordered unique-element set (`SUBCLASS Table INHERIT SetCollection`): `of(e1, ...)`, `new`, `put(item)` (`index == item`), `putAll(coll)`, `hasIndex`/`hasItem`, `remove`/`removeItem`, `union`, `intersection`, `difference`, `xor`, `subset`, `allItems`/`makeArray`, `supplier`. |
| **`.Bag`** | Multiplicity-preserving multiset (`SUBCLASS Relation INHERIT SetCollection`): `of(e1, ...)`, `new`, `put(item)` (adds another occurrence of `item == index`), `allAt(item)`, `items([item])`, `hasItem(item)`, `removeItem(item)`, `union`, `intersection`, `difference`, `xor`, `subset`, `supplier`. |
| **`.Properties`** | String-only configuration map (`SUBCLASS Directory`): `new`, `load(streamOrPath)` (`key=value` lines with `#`/`!` comments), `save(streamOrPath)`, `setProperty(k, v)` (coerces/validates `.String`), `getProperty(k [, default])`, `setWhole(k, n)`, `getWhole(k [, default])`, `setLogical(k, b)`, `getLogical(k [, default])`. |

---

## 4. Tier 3 — Ordering, Date/Time, Streams, Files & System Classes

### 4.1 Ordering & Comparators
- **`.Comparable` (`MIXINCLASS Object`):** Declares `compareTo(other)` returning `-1`, `0`, or `1`.
- **`.Orderable` (`MIXINCLASS Comparable`):** Implements `<`, `<=`, `>`, `>=` automatically in terms of `self~compareTo(other)`.
- **Comparators (`compare(lhs, rhs)` -> `-1` / `0` / `1`):**
  - `.Comparator` (delegates to `lhs~compareTo(rhs)`)
  - `.CaselessComparator` (`lhs~caselessCompareTo(rhs)`)
  - `.DescendingComparator` (`rhs~compareTo(lhs)`)
  - `.InvertingComparator~new(innerComparator)` (`-innerComparator~compare(lhs, rhs)`)
  - `.ColumnComparator~new(start, length)` & `.CaselessColumnComparator~new(start, length)` (1-based UTF-32 codepoint column slice comparison)
  - `.NumericComparator~new([digits])` (Rexx numeric comparison)

### 4.2 `.DateTime` & `.TimeSpan` (`INHERIT Orderable`)
Microsecond-resolution proleptic Gregorian calendar arithmetic:

- **`.DateTime`:**
  - **Class factories:** `new([year, month, day [, hours, minutes, seconds, microseconds]] | fullTicks)`, `fromIsoDate(str)`, `fromNormalDate(str [, sep])`, `fromStandardDate(str [, sep])`, `fromEuropeanDate(str [, sep])`, `fromUsaDate(str [, sep])`, `fromOrderedDate(str [, sep])`, `fromBaseDate(days)`, `fromTicks(seconds)`, `fromTimeStamp(str)`, `today`, `minDate` (`0001-01-01T00:00:00.000000`), `maxDate` (`9999-12-31T23:59:59.999999`).
  - **Inspectors:** `year`, `month`, `day`, `hours`, `minutes`, `seconds`, `microseconds`, `dayMinutes`, `daySeconds`, `dayMicroseconds`, `yearDay`, `weekDay`, `monthName`, `dayName`, `isLeapYear`, `daysInMonth`, `daysInYear`, `fullDate` (microseconds since `0001-01-01`), `ticks`, `baseDate`, `isoDate` (`YYYY-MM-DDTHH:MM:SS.uuuuuu`), `utcIsoDate`, `standardDate`, `normalDate`, `europeanDate`, `usaDate`, `orderedDate`, `civilTime`, `normalTime`, `longTime`, `date`, `timeOfDay` (`.TimeSpan`), `elapsed` (`.TimeSpan`), `string`.
  - **Arithmetic:** `addYears(n)`, `addWeeks(n)`, `addDays(n)`, `addHours(n)`, `addMinutes(n)`, `addSeconds(n)`, `addMicroseconds(n)`, `'+'(timeSpan)` -> `.DateTime`, `'-'(otherDateTimeOrTimeSpan)` -> `.TimeSpan` or `.DateTime`, `compareTo`, `==`, `=`, `hashCode`.
- **`.TimeSpan`:**
  - **Class factories:** `new(microseconds | hours, minutes, seconds [, microseconds] | days, hours, minutes, seconds [, microseconds])`, `fromDays(n)`, `fromHours(n)`, `fromMinutes(n)`, `fromSeconds(n)`, `fromMicroseconds(n)`, `fromNormalTime(str)`, `fromCivilTime(str)`, `fromLongTime(str)`, `fromStringFormat(str)`.
  - **Inspectors & arithmetic:** `days`, `hours`, `minutes`, `seconds`, `microseconds`, `totalDays`, `totalHours`, `totalMinutes`, `totalSeconds`, `totalMicroseconds`, `sign`, `duration` (abs), `addDays`, `addHours`, `addMinutes`, `addSeconds`, `addMicroseconds`, `+`, `-`, `*`, `/`, `compareTo`, `string` (`[-][d.]hh:mm:ss.uuuuuu`).

### 4.3 `.Stream`, `.InputStream`, `.OutputStream`, `.InputOutputStream` & `.File`
- **Stream Mixins:** `.InputStream`, `.OutputStream`, `.InputOutputStream` (`INHERIT InputStream OutputStream`).
- **`.Stream` (`SUBCLASS Object INHERIT InputOutputStream`):**
  - `new(pathOrFile)`: creates a stream descriptor. Named files default to raw `BYTE` (`U+0000..U+00FF` ordinal) mode unless `open` specifies `ENCODING <codec> [CODEPOINTS] [ERROR SYNTAX|REPLACE]` ([`LC-UNICODE`](../../../compiler/docs/levelc_unicode_and_streams.md)). Standard console streams (`.stdin`/`.input`, `.stdout`/`.output`, `.stderr`/`.error`) default to UTF-8 text.
  - **Operations:** `open([options])`, `close`, `flush`, `command(cmdStr)` (all `STREAM(..., 'C', cmdStr)` verbs including `OPEN`, `CLOSE`, `QUERY EXISTS`, `QUERY SIZE`, `QUERY DATETIME`, `QUERY STREAMTYPE`, `QUERY POSITION READ|WRITE`, `QUERY ENCODING NAME|ERROR`), `charIn([start, count])`, `charOut([str, start])`, `chars`, `lineIn([line, count])`, `lineOut([str, line])`, `lines(['N'|'C'])`, `say([str])`, `arrayIn(['LINES'|'CHARS'])`, `arrayOut(coll [, 'LINES'|'CHARS'])`, `position(offset)` / `seek(offset)`, `query(subcmd)`, `state` (`'READY'`, `'NOTREADY'`, `'UNKNOWN'`, `'ERROR'`), `description`, `qualify`, `supplier` (lazy line supplier).
- **`.File` (`SUBCLASS Object INHERIT Comparable`):**
  - **Class methods:** `separator` (`'/'` or `'\'`), `pathSeparator` (`':'` or `';'`), `isCaseSensitive`, `listRoots`, `temporaryPath`.
  - **Instance methods:** `new(path [, parentDirOrFile])`, `name`, `path`, `absolutePath` (`absoluteFile`), `normalizedPath`, `parent`, `parentFile`, `exists`, `isFile`, `isDirectory`, `isHidden`, `canRead`, `canWrite`, `setReadOnly`, `setWritable`, `length` (byte size), `lastModified` (`.DateTime`), `list` (`.Array` of child names or `.nil`), `listFiles` (`.Array` of `.File`s or `.nil`), `makeDir`, `makeDirs`, `delete`, `deleteDir`, `renameTo(destFile)`, `string`, `compareTo`, `==`, `=`, `hashCode`.

### 4.4 `.Monitor`, `.Message`, `.Alarm`, `.Ticker`, `.RexxInfo`, `.RexxQueue` & `.Validate`
- **`.Monitor`:** LIFO forwarding wrapper (`new([dest])`, `current`, `destination([newDest])` [pushes when given, pops when omitted], `unknown(msgName, args)` forwarding to `current`). Powers `.output`, `.error`, `.input`, `.debuginput`, `.traceoutput`.
- **`.Message`:** Synchronous and asynchronous reified message send (`new(target, msgName [, 'INDIVIDUAL'|'ARRAY', args...])`, `send([newTarget])`, `sendWith(newTarget, argsArray)` / `send`, `start([newTarget])`, `startWith(newTarget, argsArray)`, `wait` [blocks via `FIBERPARK` while async execution is in progress], `result` [blocks while running; re-raises the captured condition if `hasError == .true`], `completed`, `hasResult`, `hasError`, `errorCondition` [captured `CONDITION('O')` `.Directory` or `.nil`], `target`, `messageName`, `arguments`).
- **`.Alarm`:** One-shot asynchronous timer over `rxfiber` timed `FIBERPARK`: `new(timeSpec, messageObj [, attachment])` (accepting positive numeric seconds, `'hh:mm:ss[.uuuuuu]'` span strings, `.TimeSpan`, or future `.DateTime`), `cancel` (sets `cancelled = .true` and wakes the parked timer fiber immediately so program teardown never blocks), `cancelled`, `triggered`, `attachment`.
- **`.Ticker`:** Periodic asynchronous timer over `rxfiber` timed `FIBERPARK`: `new(intervalSpec, messageObj [, attachment])`, `cancel` (sets `cancelled = .true` and wakes the timer fiber immediately), `cancelled`, `triggerCount`, `attachment`.
- **`.RexxInfo` (`.rexxinfo` singleton):** `architecture` (`64`), `digits` (`9`), `endian` (`'LITTLE'`/`'BIG'`), `executable` (`.File`), `form` (`'SCIENTIFIC'`), `fuzz` (`0`), `internalDigits`, `languageLevel` (`'5.00'` / `'cREXX-LevelO-Stage1'`), `majorVersion` (`5`), `minorVersion` (`1`), `modification` (`0`), `name` (`'cREXX-LevelO (Pure-Rexx ooRexx)'`), `package`, `platform` (`'MACOSX'`/`'LINUX'`/`'WINDOWS'`), `directorySeparator`, `lineEnd`, `pathSeparator`, `caseSensitiveFiles`.
- **`.RexxQueue` (`.stdque`):** In-process external data queue (`new([name])`, `create([name])`, `delete`, `exists`, `get`, `set(newName)`, `push([str])`, `queue([str])`, `pull`, `lineIn`, `lineOut([str])`, `queued`, `empty`, `makeArray`, `supplier`).
- **`.Validate`:** Standard argument validation helpers raising canonical ooRexx `SYNTAX 88.9xx` / `93.9xx` errors (`classType(argName, val, cls)`, `logical(argName, val)`, `number(argName, val)`, `nonNegativeNumber(argName, val)`, `positiveNumber(argName, val)`, `wholeNumber(argName, val [, digits])`, `nonNegativeWholeNumber(argName, val)`, `positiveWholeNumber(argName, val)`, `wholeNumberRange(argName, val, min, max)`).

---

## 5. Clean-Room Standard Companion Packages (`::REQUIRES`)

- **`json.cls` (`::CLASS Json PUBLIC`):** Clean-room RFC 8259 JSON parser and serializer mapping JSON objects <-> `.Directory`, arrays <-> `.Array`, strings <-> UTF-32 `.String` (including `\uXXXX` and surrogate pairs decoded to exact UTF-32 scalars!), numbers <-> Rexx numeric `.String`, `true`/`false` <-> `.JsonBoolean` / `.true` / `.false`, and `null` <-> `.nil`. Supports `.Json~new~fromJson(str)` and class-method `.Json~fromJson(str)` / `.Json~toJson(obj [, legible])`, satisfying unmodified `awfy_json.rex` and `json_parser.rex`.
- **`rxmath` (`::ROUTINE ... EXTERNAL "LIBRARY rxmath ..."` / `::REQUIRES 'rxmath' LIBRARY`):** Pure-Rexx `NUMERIC DIGITS`-aware implementations in `stdlib/llobifs.crexx` of **`RxCalcSqrt` (and `sqrt`), `RxCalcPower`, and `RxCalcPi`** satisfying unmodified `awfy_nbody.rex` with zero native C plugins (other `rxmath` routine names raise `SYNTAX 43.1`).
