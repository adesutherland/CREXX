# Level N Clean-Room Pure-Rexx Standard Library Reference

Every standard-library class in `research/netrexx/stdlib/` is an original **clean-room pure-Rexx** implementation running natively on RXVM (`rxbvm` and `rxtvm`) with zero Java/JVM runtime dependency. Package names map `.` to `_` in cREXX namespaces (`netrexx.lang` -> `netrexx_lang`, `netrexx.unicode` -> `netrexx_unicode`, `java.lang` -> `java_lang`, etc.).

---

## 1. `netrexx.lang.*` (`namespace netrexx_lang`)

Implicitly imported by all `.nrx` compilation units.

### 1.1 `netrexx.lang.Rexx`
Implements `java.lang.Comparable`, `java.lang.CharSequence`.

`Rexx` combines an immutable UTF-8/UTF-32 scalar text/decimal string with an optional lazy associative stem table (`RexxNode` dictionary) and default stem seed value.

#### Constructors & Conversions
- `Rexx(boolean)` (`'1'` or `'0'`), `Rexx(byte)`, `Rexx(short)`, `Rexx(char)` (1-codepoint string), `Rexx(int)`, `Rexx(long)`, `Rexx(float)`, `Rexx(double)`
- `Rexx(String)`, `Rexx(char[])`, `Rexx(String[])` (space-joined words)
- `Rexx(Rexx)` — copies scalar value (use `copyindexed` to clone indexed stem entries)
- Primitive extractors (throw `NumberFormatException` / `NotCharacterException` / `NotLogicException` when out of domain):
  - `toboolean() returns boolean` (`'0'` or `'1'`)
  - `tobyte() returns byte`, `toshort() returns short`, `toint() returns int`, `tolong() returns long`
  - `tofloat() returns float`, `todouble() returns double`
  - `tochar() returns char` (requires `length() == 1`, returns full UTF-32 scalar `0..0x10FFFF`)
  - `toString() returns String`, `toCharArray() returns char[]`

#### Associative Indexed Stems (`RexxNode`)
When a `Rexx` variable is initialized (`stem = 'DEFAULT'`), its scalar value becomes the default seed for uninitialized keys:
- `r[key]` / `r.getnode(key = Rexx) returns RexxNode`: reads or assigns entry `key`; multi-index `r[k1, k2]` chains nested `Rexx` sub-stems automatically, inheriting the root seed value.
- `exists(key = Rexx) returns Rexx` (`'1'` if `key` has an explicitly assigned live value, `'0'` otherwise).
- `copyindexed(other = Rexx) returns Rexx`: replaces/merges this instance's indexed table with a shallow clone of `other`'s live indexed nodes.
- Assign `r[key] = null` drops `key` so `r.exists(key)` returns `'0'` and `r[key]` reverts to the stem's seed value.
- `loop k over r` iterates over a snapshot of all currently existing keys (`exists(k) = 1`) on `r`.

#### Built-In Rexx String & Numeric Methods (1-Based Positions)
All classic NetRexx BIF methods are available on `Rexx` instances (1-based codepoint indexing):

| Family | Methods |
| --- | --- |
| **Inspection & Length** | `length()`, `datatype([opt])`, `abbrev(info [, len])`, `compare(target [, pad])`, `verify(ref [, opt [, start]])`, `countstr(needle)` |
| **Substrings & Slicing** | `substr(n [, len [, pad]])`, `left(len [, pad])`, `right(len [, pad])`, `delstr(n [, len])`, `insert(new [, n [, len [, pad]]])`, `overlay(new [, n [, len [, pad]]])`, `charat(index0)` *(0-based Java bridge helper)* |
| **Search & Replace** | `pos(needle [, start])`, `lastpos(needle [, start])`, `changestr(needle, newneedle)`, `translate(tableo, tablei [, pad])` |
| **Whitespace & Formatting** | `strip([opt [, char]])`, `space([n [, pad]])`, `center(len [, pad])` / `centre(len [, pad])`, `copies(n)`, `reverse()`, `sequence(final)` |
| **Words** | `words()`, `word(n)`, `wordindex(n)`, `wordlength(n)`, `wordpos(phrase [, start])`, `subword(n [, len])`, `delword(n [, len])` |
| **Casing** | `upper([n [, len]])`, `lower([n [, len]])` |
| **Numeric & Radix** | `abs()`, `sign()`, `max(rhs)`, `min(rhs)`, `trunc([n])`, `format([before [, after [, explaces [, exdigits [, exform]]]]])`, `b2x()`, `x2b()`, `c2d([n])`, `c2x()`, `d2c([n])`, `d2x([n])`, `x2c()`, `x2d([n])` |

#### Decimal Operator Methods (`RexxOperators`)
Used by `nobinary` expression lowering with an explicit or frame-active `RexxSet`:
- Arithmetic: `OpAdd`, `OpSub`, `OpMult`, `OpDiv`, `OpDivI` (`%`), `OpRem` (`//`), `OpPow` (`**`), `OpPlus`, `OpMinus`
- Concatenation: `OpCc` (`||`), `OpCcblank` (`' '`)
- Comparison (`boolean` result): `OpEq`, `OpNotEq`, `OpLt`, `OpLtEq`, `OpGt`, `OpGtEq`, `OpEqS` (`==`), `OpNotEqS` (`\==`), `OpLtS` (`<<`), `OpLtEqS` (`<<=`), `OpGtS` (`>>`), `OpGtEqS` (`>>=`)
- Logical: `OpAnd`, `OpOr`, `OpXor`, `OpNot`

### 1.2 Supporting `netrexx.lang` Classes & Exceptions
- **`RexxNode`**: Mutable cell backing a single associative stem entry (`leaf() returns Rexx`, `setLeaf(Rexx)`).
- **`RexxSet`**: Holds `digits` (`int`, default `9`) and `form` (`SCIENTIFIC = 1`, `ENGINEERING = 2`). Constructors `RexxSet()`, `RexxSet(digits = int)`, `RexxSet(digits = int, form = int)`; methods `setDigits(int)`, `setForm(int)`.
- **`RexxIO`**: `Say(text = String)`, `Say(text = Rexx)`, `Ask() returns Rexx`.
- **`RexxParse`**: Stateless template matcher lowering `parse expr template` clauses across word, literal, variable-delimiter, and 1-based column/offset patterns.
- **Exceptions (all extend `java.lang.RuntimeException`):**
  - `BadArgumentException` — invalid BIF argument length/range/pad.
  - `BadColumnException` — invalid `parse` column position (`< 1`).
  - `BadNumericException` — non-numeric `Rexx` operand in arithmetic or `numeric digits`.
  - `DivideException` — division or remainder by zero.
  - `ExponentOverflowException` — decimal exponent out of supported range.
  - `NoOtherwiseException` — unmatched `select` with no `otherwise` arm.
  - `NotCharacterException` — `tochar()` called on a `Rexx` value whose scalar length is not `1`.
  - `NotLogicException` — logical operator or `toboolean()` applied to a `Rexx` value other than `'0'` or `'1'`.

---

## 2. `netrexx.unicode.*` & `java.text.Normalizer`

Backed directly by cREXX's precompiled `bin/rxunicode-core.rxbin` (Unicode **17.0.0**) with zero duplicated UCD tables ([CREXX_UNICODE.md](../../../docs/ai-context/CREXX_UNICODE.md)).

### 2.1 `netrexx.unicode.Unicode`
Stateless `public final` service class exposing Unicode 17.0.0 normalization, full case mapping, case folding, and streaming grapheme operations on `String`:

| Method Signature | Behaviour |
| --- | --- |
| `version() static returns String` | Returns `"17.0.0"`. |
| `toNFC(s = String)`, `toNFD(s = String)`, `toNFKC(s = String)`, `toNFKD(s = String)` | Canonical and compatibility Unicode normalization (`String`). |
| `isNFC(s = String)`, `isNFD(s = String)`, `isNFKC(s = String)`, `isNFKD(s = String)` | Allocation-free normalization checks (`boolean`, using Quick_Check for NFC/NFKC). |
| `toUppercase(s = String) static returns String` | Full default locale-neutral uppercase mapping (may expand, e.g., `'straße' -> 'STRASSE'`). |
| `toLowercase(s = String) static returns String` | Full default locale-neutral lowercase mapping including Greek `Final_Sigma` context (`'ΣΙΣ' -> 'σις'`). |
| `toCasefold(s = String) static returns String` | Full default case folding (`C + F` mappings; `'Straße' -> 'strasse'`). |
| `toSimpleCasefold(s = String) static returns String` | Non-expanding 1-to-1 simple case folding (`C + S`). |
| `toTurkicCasefold(s = String)`, `toTurkicSimpleCasefold(s = String)` | Turkic `İ`/`I`/`ı`/`i` case folding variants. |
| `graphemeCount(s = String) static returns int` | Streams extended grapheme clusters (UAX #29 rev 47 `UAX29-C1-1`) without allocating an index array. |
| `graphemeSubstr(s = String, start1 = int, len = int, pad = String ' ') static returns String` | 1-based grapheme-cluster substring with 1-grapheme padding. |
| `graphemePos(needle = String, haystack = String, start1 = int 1) static returns int` | 1-based grapheme-aligned exact search (`0` if not found). |
| `graphemeReverse(s = String) static returns String` | Reverses cluster order while preserving internal codepoint order inside every cluster. |

### 2.2 `netrexx.unicode.Graphemes` & `netrexx.unicode.GraphemeIterator`
Immutable indexed snapshot of a `String`'s UAX #29 extended grapheme cluster boundaries for repeated random access and iteration:
- **`Graphemes(text = String)`** — computes and caches the packed boundary table once.
  - `text() returns String`, `count() returns int`, `version() returns String` (`"17.0.0"`), `profile() returns String` (`"UAX29-C1-1"`).
  - `at(pos1 = int) returns String` — returns the cluster at **1-based** cluster index `1..count()` (signals `IndexOutOfBoundsException` out of range).
  - `substr(start1 = int [, len = int [, pad = String]]) returns String`, `pos(needle = String [, start1 = int]) returns int`, `reverse() returns String`.
  - `codepointStart(pos1 = int) returns int` (0-based `String` codepoint offset of cluster `pos1`) and `codepointLength(pos1 = int) returns int` (number of Unicode scalars in cluster `pos1`).
  - `iterator() returns GraphemeIterator` (also implements `java.lang.Iterable` so `loop cluster over Graphemes(text)` works directly!).
- **`GraphemeIterator`** (implements `java.util.Iterator`):
  - `hasNext() returns boolean`, `next() returns String` (throws `NoSuchElementException` when exhausted), `index() returns int` (current 1-based cluster index, `0` before first `next()`), `reset()`.

### 2.3 `netrexx.unicode.Bytes` & `netrexx.unicode.CodingPolicy`
Explicit text `<->` byte-array (`byte[]`) codecs backed by `rxunicode..encode` / `rxunicode..decode`:
- **Supported encodings (`11`):** `"UTF-8"`, `"UTF-16BE"`, `"UTF-16LE"`, `"UTF-32BE"`, `"UTF-32LE"`, `"US-ASCII"`, `"ISO-8859-1"`, `"Windows-1252"`, `"IBM437"`, `"IBM850"`, `"IBM1047"`. (BOM bytes are never implicitly added or stripped.)
- `Bytes.isEncodingSupported(encoding = String) static returns boolean`
- `Bytes.isDecodable(data = byte[], encoding = String 'UTF-8') static returns boolean`
- `Bytes.encode(text = String, encoding = String 'UTF-8') static returns byte[] signals CharacterCodingException` — strict encoding; throws `CharacterCodingException` on unmappable scalars or `IllegalArgumentException` on unknown encoding.
- `Bytes.encodeReplacing(text = String, encoding = String, replacement = byte[]) static returns byte[]` — substitutes validated non-empty target `replacement` bytes for unmappable scalars.
- `Bytes.decode(data = byte[], encoding = String 'UTF-8') static returns String signals CharacterCodingException` — strict decoding (rejects overlong UTF-8, CESU-8 surrogates `ED A0 80..ED BF BF`, truncated sequences, and out-of-range scalars `> U+10FFFF`).
- `Bytes.decodeReplacing(data = byte[], encoding = String, replacement = String '\uFFFD') static returns String` — substitutes non-empty `replacement` text for each maximal malformed byte subpart.
- **`CodingPolicy`**: constants `CodingPolicy.STRICT` and `CodingPolicy.REPLACE`.

### 2.4 `java.text.Normalizer`
- Nested class/enum `Normalizer.Form` with constants `NFC`, `NFD`, `NFKC`, `NFKD`.
- `Normalizer.normalize(src = CharSequence, form = Normalizer.Form) static returns String`
- `Normalizer.isNormalized(src = CharSequence, form = Normalizer.Form) static returns boolean`

---

## 3. Tier 1 `java.lang.*` (`namespace java_lang`)

Implicitly imported by all `.nrx` compilation units.

### 3.1 Root Types & Core Interfaces
- **`Object`**: `Object()`, `equals(other = Object) returns boolean` (default handle identity `this == other`), `hashCode() returns int`, `toString() returns String` (`<ClassName>@<id>`), `getClass() returns Class`.
- **`Class`**: `getName() returns String`, `getSimpleName() returns String`, `isInterface() returns boolean`, `isArray() returns boolean`, `toString() returns String`.
- **Interfaces**: `CharSequence` (`length()`, `charAt(int)`, `subSequence(int, int)`, `toString()`), `Comparable` (`compareTo(Object) returns int`), `Iterable` (`iterator() returns java.util.Iterator`), `Appendable` (`append(CharSequence)`, `append(CharSequence, int, int)`, `append(char)`), `Runnable` (`run()`).
- **`Thread`** (cooperative fiber concurrency over RXVM `rxfiber`, implements `Runnable`):
  - Constructors: `Thread()`, `Thread(Runnable)`, `Thread(name = String)`, `Thread(Runnable, name = String)` (subclasses may also `extends Thread` and override `method run()`).
  - Instance methods: `start()`, `join()`, `isAlive() returns boolean`, `getName() returns String`, `setName(String)`, `getId() returns long`, `run()`.
  - Static methods: `Thread.yield()`, `Thread.currentThread() returns Thread`.

### 3.2 `String` & `StringBuilder` (UTF-32 Scalar Surface)
- **`String`** (final, immutable, implements `CharSequence`, `Comparable`):
  - Constructors: `String()`, `String(String)`, `String(char[])`, `String(char[], offset = int, count = int)`, `String(int[] codePoints, offset = int, count = int)`, `String(byte[], Charset)`, `String(byte[], encoding = String)`, `String(byte[])` (UTF-8 default).
  - **Scalar indexing (0-based Unicode codepoints):**
    - `length() returns int` — number of Unicode scalar codepoints.
    - `charAt(index = int) returns char` — UTF-32 scalar at `index`.
    - `codePointAt(index = int) returns int` — identical value to `int(charAt(index))`!
    - `codePointCount(beginIndex = int, endIndex = int) returns int` — validated `endIndex - beginIndex`.
  - Slicing & search: `substring(begin = int)`, `substring(begin = int, end = int)`, `subSequence(begin = int, end = int)`, `indexOf(cp = int [, from = int])`, `indexOf(str = String [, from = int])`, `lastIndexOf(cp = int [, from = int])`, `lastIndexOf(str = String [, from = int])`, `startsWith(prefix = String [, toffset = int])`, `endsWith(suffix = String)`, `contains(s = CharSequence)`, `isEmpty()`.
  - Comparison: `equals(Object)`, `equalsIgnoreCase(String)`, `compareTo(String)`, `compareToIgnoreCase(String)`, `hashCode()`.
  - Transform & encode: `trim()`, `strip()`, `toUpperCase()`, `toLowerCase()`, `concat(String)`, `replace(oldChar = char, newChar = char)`, `replace(target = CharSequence, replacement = CharSequence)`, `split(delimiter = String) returns String[]`, `toCharArray() returns char[]`, `getBytes() returns byte[]` (UTF-8), `getBytes(Charset) returns byte[]`, `getBytes(encoding = String) returns byte[]`, `String.valueOf(...)`.
- **`StringBuilder`** (mutable, implements `CharSequence`, `Appendable`):
  - `StringBuilder()`, `StringBuilder(capacity = int)`, `StringBuilder(str = String)`
  - `append(...)` overloads for `String`, `CharSequence`, `(CharSequence, start = int, end = int)`, `char`, `char[]`, `(char[], offset = int, len = int)`, `boolean`, `int`, `long`, `double`, `Object`
  - `appendCodePoint(cp = int) returns StringBuilder` — appends valid Unicode scalar `cp`; throws `IllegalArgumentException` if `cp < 0`, `cp > 0x10FFFF`, or `0xD800 <= cp <= 0xDFFF`.
  - `length()`, `charAt(int)`, `codePointAt(int)`, `substring(int [, int])`, `delete(start = int, end = int)`, `deleteCharAt(int)`, `setLength(int)`, `reverse()`, `toString()`.

### 3.3 `Character` (UTF-32 Scalar Contract)
- Constants: `MIN_CODE_POINT = 0`, `MAX_CODE_POINT = 1114111` (`0x10FFFF`), `MIN_SUPPLEMENTARY_CODE_POINT = 65536` (`0x10000`), `MIN_HIGH_SURROGATE = 55296` (`0xD800`), `MAX_HIGH_SURROGATE = 56319` (`0xDBFF`), `MIN_LOW_SURROGATE = 56320` (`0xDC00`), `MAX_LOW_SURROGATE = 57343` (`0xDFFF`), `MIN_SURROGATE = 55296`, `MAX_SURROGATE = 57343`.
- **`Character.charCount(cp = int) static returns int`**: Returns **`1`** for all valid Unicode codepoints (`0..0x10FFFF`), matching `String.length()` and `String.codePointAt(p)` 1-to-1!
- **`Character.toChars(cp = int) static returns char[]`**: Returns a 1-element `char[1]` containing `char(cp)` for every valid Unicode scalar (`0..0xD7FF`, `0xE000..0x10FFFF`). Throws `IllegalArgumentException` if `cp < 0`, `cp > 0x10FFFF`, or `0xD800 <= cp <= 0xDFFF`.
- Classification & conversion: `isValidCodePoint(int)`, `isBmpCodePoint(int)`, `isSupplementaryCodePoint(int)`, `isSurrogate(int)`, `isDigit(int)`, `isLetter(int)`, `isLetterOrDigit(int)`, `isWhitespace(int)`, `isSpaceChar(int)`, `isUpperCase(int)`, `isLowerCase(int)`, `toUpperCase(int)`, `toLowerCase(int)`, `digit(cp = int, radix = int)`, `valueOf(char)`, `charValue()`.

### 3.4 Numeric/Boolean Wrappers, `Math`, `System` & `Throwable` Hierarchy
- **Wrappers:**
  - `Boolean` (`TRUE`, `FALSE`, `valueOf`, `parseBoolean`, `booleanValue`)
  - `Byte` (`MIN_VALUE = -128`, `MAX_VALUE = 127`, `valueOf`, `parseByte`, `byteValue`, **`toUnsignedInt(b = byte) static returns int`** returning `0..255`)
  - `Short` (`MIN_VALUE`, `MAX_VALUE`, `valueOf`, `parseShort`, `shortValue`, `toUnsignedInt`)
  - `Integer` (`MIN_VALUE`, `MAX_VALUE`, `valueOf`, `parseInt(String)`, `parseInt(String, radix = int)`, `intValue`, `toHexString`, `toBinaryString`, `toOctalString`, `toString`, `compare`, `rotateLeft(int, int)`, `rotateRight(int, int)`)
  - `Long` (`MIN_VALUE`, `MAX_VALUE`, `valueOf`, `parseLong(String [, radix])`, `longValue`, `toHexString`, `toString`, `compare`, `rotateLeft(long, int)`, `rotateRight(long, int)`)
  - `Float`, `Double` (`NaN`, `POSITIVE_INFINITY`, `NEGATIVE_INFINITY`, `valueOf`, `parseDouble`, `doubleValue`, `isNaN`, `isInfinite`)
- **`Math`**: `PI`, `E`, `abs`, `min`, `max`, `sqrt`, `pow`, `exp`, `log`, `log10`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `floor`, `ceil`, `round`, `signum`.
- **`System`**:
  - `arraycopy(src = Object, srcPos = int, dest = Object, destPos = int, length = int) static` (overlap-safe for same-array copies; checks bounds and element assignability)
  - `gc() static` (triggers synchronous cyclic mark-sweep `nrxrt._heap` garbage collection over `_rxroots` and arms `_rxcheckpoint`)
  - `exit(status = int) static`
  - `currentTimeMillis() static returns long`, `nanoTime() static returns long`
  - `getenv(name = String) static returns String`, `getProperty(key = String [, def = String]) static returns String`
  - `out` and `err` (`java.io.PrintStream` with `print(...)`, `println(...)`, `flush()`)
- **`Throwable` Hierarchy:**
  - `Throwable(message = String '', cause = Throwable null)` (`getMessage()`, `getCause()`, `initCause(Throwable)`, `toString()`, `printStackTrace()`)
  - `Error` -> `AssertionError`, `OutOfMemoryError`, `StackOverflowError`
  - `Exception` -> `IOException` (`java.io`), `ReflectiveOperationException`
  - `RuntimeException` (unchecked) -> `NullPointerException`, `IllegalArgumentException` (-> `NumberFormatException`), `IllegalStateException`, `IndexOutOfBoundsException` (-> `ArrayIndexOutOfBoundsException`, `StringIndexOutOfBoundsException`), `ArithmeticException`, `ClassCastException`, `UnsupportedOperationException`, `NoSuchElementException` (`java.util`).

---

## 4. Tier 2 `java.util.*`, `java.io.*` & `java.nio.*`

### 4.1 `java.util.*` (`namespace java_util`)
- **Interfaces:** `Iterator` (`hasNext()`, `next()`, `remove()`), `Collection`, `List`, `Set`, `Map` (`Map.Entry` with `getKey()`, `getValue()`, `setValue(Object)`).
- **`ArrayList`** (implements `List`, `Iterable`):
  - `ArrayList()`, `ArrayList(initialCapacity = int)`, `ArrayList(Collection)`
  - `add(Object) returns boolean`, `add(index = int, Object)`, `get(index = int) returns Object`, `set(index = int, Object) returns Object`, `remove(index = int) returns Object`, `remove(Object) returns boolean`, `clear()`, `size() returns int`, `isEmpty() returns boolean`, `contains(Object) returns boolean`, `indexOf(Object) returns int`, `toArray() returns Object[]`, `iterator() returns Iterator`.
- **`LinkedList`** (implements `List`, `Iterable`): adds `addFirst`, `addLast`, `getFirst`, `getLast`, `removeFirst`, `removeLast`.
- **`HashMap` & `LinkedHashMap`** (implement `Map`):
  - `HashMap()` / `LinkedHashMap()` (`LinkedHashMap` preserves deterministic key insertion order across `keySet()`, `values()`, and `entrySet()`, as relied upon by `json_parser.nrx`).
  - `put(key = Object, value = Object) returns Object` (supports `null` key and `null` values), `get(key = Object) returns Object`, `getOrDefault(key = Object, def = Object) returns Object`, `containsKey(Object) returns boolean`, `containsValue(Object) returns boolean`, `remove(key = Object) returns Object`, `clear()`, `size() returns int`, `isEmpty() returns boolean`, `keySet() returns Set`, `values() returns Collection`, `entrySet() returns Set`.
- **`HashSet` & `LinkedHashSet`** (implement `Set`, `Iterable`): `add`, `contains`, `remove`, `clear`, `size`, `isEmpty`, `iterator`.
- **`Arrays`**: `equals(a, b)` (overloads for `byte[]`, `int[]`, `long[]`, `char[]`, `boolean[]`, `Object[]`), `fill(arr, val)` and `fill(arr, from, to, val)`, `copyOf(arr, newLen)`, `copyOfRange(arr, from, to)`, `asList(Object[]) returns List`, `toString(arr) returns String`, `sort(arr)`.
- **`Collections` & `Objects`**: `Collections.emptyList()`, `Collections.singletonList(Object)`, `Objects.equals(a, b)`, `Objects.hashCode(o)`, `Objects.requireNonNull(o [, msg])`.

### 4.2 `java.io.*` (`namespace java_io`)
- **Interfaces & Exceptions:** `Closeable` (`close()`), `Flushable` (`flush()`), `IOException`, `FileNotFoundException`, `EOFException`, `UnsupportedEncodingException`.
- **`File`**: `File(pathname = String)`, `File(parent = String, child = String)`, `getPath() returns String`, `getName() returns String`, `exists() returns boolean`, `length() returns long`, `delete() returns boolean`, `toPath() returns java.nio.file.Path`.
- **Byte & Character Streams:**
  - `InputStream`, `ByteArrayInputStream(byte[])`
  - `OutputStream`, `ByteArrayOutputStream()` (`write(int)`, `write(byte[], off, len)`, `toByteArray()`, `toString(Charset)`), `PrintStream` (`print`, `println`)
  - `Reader`, `StringReader(String)`, `BufferedReader(Reader)` (`readLine() returns String`)
  - `Writer`, `StringWriter()` (`write(String)`, `toString()`).

### 4.3 `java.nio.*`, `java.nio.charset.*` & `java.nio.file.*`
Designed to satisfy the strict UTF-8 validation and whole-file I/O patterns used in `packages/rexx-csv/netrexx/` (`CsvContracts.nrx`, `CsvChecks.nrx`, `NetRexxDemo.nrx`):
- **`java.nio.ByteBuffer` & `java.nio.CharBuffer`**:
  - `ByteBuffer.wrap(array = byte[])`, `ByteBuffer.wrap(array = byte[], offset = int, length = int)`, `ByteBuffer.allocate(capacity = int)`
  - `position()`, `position(int)`, `limit()`, `limit(int)`, `capacity()`, `remaining()`, `hasRemaining()`, `flip()`, `rewind()`, `get()`, `put(byte)`, `array() returns byte[]`
  - `CharBuffer` (implements `CharSequence`): `wrap(CharSequence)`, `length()`, `charAt(int)`, `subSequence(int, int)`, `toString()`.
- **`java.nio.charset.*`**:
  - `Charset`: `Charset.forName(name = String) returns Charset`, `name() returns String`, `newDecoder() returns CharsetDecoder`, `newEncoder() returns CharsetEncoder`.
  - `StandardCharsets`: `UTF_8`, `US_ASCII`, `ISO_8859_1`, `UTF_16BE`, `UTF_16LE`.
  - `CodingErrorAction`: `REPORT`, `REPLACE`, `IGNORE`.
  - `CharsetDecoder`: `onMalformedInput(CodingErrorAction) returns CharsetDecoder`, `onUnmappableCharacter(CodingErrorAction) returns CharsetDecoder`, `replaceWith(String)`, `decode(in = ByteBuffer) returns CharBuffer signals CharacterCodingException` (delegates to `netrexx.unicode.Bytes.decode` under `REPORT` and `Bytes.decodeReplacing` under `REPLACE`).
  - `CharsetEncoder`: `onMalformedInput(CodingErrorAction)`, `onUnmappableCharacter(CodingErrorAction)`, `encode(in = CharBuffer) returns ByteBuffer signals CharacterCodingException`.
  - Exceptions (extend `java.io.IOException`): `CharacterCodingException` -> `MalformedInputException`, `UnmappableCharacterException`.
- **`java.nio.file.*`**:
  - `Path` & `Paths.get(first = String)` (`toString()`, `getFileName()`, `toFile()`).
  - `OpenOption`, `StandardOpenOption` (`READ`, `WRITE`, `CREATE`, `TRUNCATE_EXISTING`, `APPEND`).
  - `InvalidPathException` (extends `IllegalArgumentException`: rejects empty paths or paths containing embedded `U+0000` `NUL`).
  - `Files`:
    - `Files.size(path = Path) static returns long signals IOException`
    - `Files.exists(path = Path) static returns boolean`
    - `Files.readAllBytes(path = Path) static returns byte[] signals IOException` (backed by Level B `readbinary`)
    - `Files.write(path = Path, bytes = byte[], options = OpenOption[]) static returns Path signals IOException` (backed by Level B `writebinary`)
    - `Files.readString(path = Path [, cs = Charset]) static returns String signals IOException`
    - `Files.writeString(path = Path, csq = CharSequence [, cs = Charset]) static returns Path signals IOException`.
