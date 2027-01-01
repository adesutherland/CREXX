# Phase 2 Specification: Hybrid Pure-Rexx / JVM Interoperability Bridge (`NRX-AC-09`)

**Status:** Engineering specification complete; **implementation deferred to Stage 2 (`NRX-STEP-06`) pending explicit approval from Adrian**.\
**Stage 1 Boundary:** Stage 1 (`NRX-STEP-01` – `NRX-STEP-05`) builds and executes 100% pure Rexx on RXVM with `java` and `javac` completely absent. Zero JVM bridge code is active in Stage 1.

---

## 1. Architectural Objectives & Non-Negotiable Constraints

NetRexx's historical superpower is seamless consumption of existing Java libraries (`import org.apache.pdfbox...`, `import java.sql...`). When Level N advances to Stage 2, external `.class` and `.jar` interoperability must respect four cREXX architectural invariants (`AGENTS.md`):

1. **100% Pure-Rexx Compiler (`rxc-n`):** Compiling a `.nrx` program against external `.class` or `.jar` files must **never** invoke `javap`, launch a JVM subprocess during compilation, or link C/RXPA native code into the compiler. All `.class` constant-pool parsing and `.jar` ZIP/DEFLATE extraction is performed in pure Rexx (`compiler/llnclassreader.crexx`).
2. **Zero Impact When Unused:** Programs that only use `netrexx.*` and clean-room `java.*` standard-library classes compile to pure RXVM `.rxbin` images and never spawn or load a JVM.
3. **Sanitizer-Safe Default Runtime (`JvmIpcTransport`):** Embedding `libjvm.so` / `libjvm.dylib` in-process inside `rxbvm`/`rxtvm` hijacks `SIGSEGV`/`SIGBUS`/`SIGUSR2` handlers (for HotSpot implicit null checks and safepoint polling) and allocates untracked JIT code caches that break `tools/asan-run.sh` ASan/LSan component-memory gates. Therefore, the **mandatory default runtime transport** is an out-of-process binary-IPC helper (`JvmIpcTransport` + `nrx-jvm-helper.jar`).
4. **Strict RFC 3629 UTF-8 / Unicode Scalar Boundary:** All strings crossing between RXVM and the JVM are validated as strict RFC 3629 UTF-8; unpaired UTF-16 surrogates from external Java libraries are rejected at the transport boundary before they can enter RXVM `.string` registers.

---

## 2. Pure-Rexx `.class` & `.jar` Metadata Reader (`compiler/llnclassreader.crexx`)

When `rxc-n` is invoked with `--java-classpath <path1[:path2...]>`, unresolved `import` directives fall back from pure-Rexx `.rxbin` contracts (`lltypedimports`) to `llnclassreader.crexx` (`options levelb -x`).

### 2.1 ZIP Central Directory & Pure-Rexx RFC 1951 DEFLATE Reader
`.jar` (and JDK `jmods/*.jmod` with 4-byte `JM\x01\x00` header offset) archives are indexed once per compile session:
1. **End-of-Central-Directory (EOCD) & ZIP64 Locator Scan:** Reads `.jar` via Level B `readbinary(jarPath) = .binary`, locates EOCD signature `0x06054B50` (and ZIP64 EOCD `0x06064B50` for archives $> 4\text{ GiB}$), and builds an in-memory associative map `internal_class_path -> (local_header_offset, comp_method, comp_size, uncomp_size)` in a single linear pass over the Central Directory (`0x02014B50`).
2. **On-Demand Entry Extraction:** Only `.class` entries actually referenced by transitive `import` / supertype / signature resolution are decompressed:
   - Compression method `0` (`STORED`): zero-copy `.binary` slice via `BSUBSTR`.
   - Compression method `8` (`DEFLATE`, RFC 1951): pure-Rexx bit-stream reader over `.binary` (`BGETU8`/`BGETU16`/`BGETU32`) supporting uncompressed blocks (`BTYPE=00`), fixed Huffman trees (`BTYPE=01`), and canonical dynamic Huffman lookup tables (`BTYPE=10`) with a 32 KiB sliding output ring buffer.

### 2.2 JVMS §4 `.class` Binary Parser (Class File Versions `45.3` – `69.0`+)
Given a decompressed `.class` `.binary` buffer, `llnclassreader` extracts type signatures without decoding method bytecode (`Code` attributes are skipped in $O(1)$ via `attribute_length`):

1. **Header Check:** Verifies `magic == 0xCAFEBABE`, reads `minor_version` and `major_version`.
2. **Constant Pool Table (`1 .. constant_pool_count - 1`):**
   - Decodes all 17 JVMS constant tags (`1` `Utf8`, `3` `Integer`, `4` `Float`, `5` `Long`, `6` `Double`, `7` `Class`, `8` `String`, `9` `Fieldref`, `10` `Methodref`, `11` `InterfaceMethodref`, `12` `NameAndType`, `15` `MethodHandle`, `16` `MethodType`, `17` `Dynamic`, `18` `InvokeDynamic`, `19` `Module`, `20` `Package`).
   - Honors JVMS §4.4.5 2-slot indexing for `CONSTANT_Long` and `CONSTANT_Double`.
   - Converts Modified UTF-8 (`C0 80` for `U+0000` and 6-byte `ED Ax xx ED Bx xx` supplementary pairs) in `CONSTANT_Utf8` entries into strict RFC 3629 UTF-8 `.string` symbols; unpaired surrogates in identifier names fail closed with `#CORRUPT_CLASSFILE_UTF8`.
3. **Class Hierarchy & Modifiers:** Extracts `access_flags` (`ACC_PUBLIC`, `ACC_FINAL`, `ACC_INTERFACE`, `ACC_ABSTRACT`, `ACC_ENUM`), `this_class`, `super_class`, and `interfaces[]`.
4. **Fields & Methods Projection:**
   - Parses JVMS §4.3 field and method descriptors (e.g., `(Ljava/lang/String;I)[B`) directly into `llntypes` formal type vectors so external Java methods participate natively in `RxConverter` overload cost scoring alongside pure-Rexx classes.
   - Reads `ConstantValue` (for compile-time inlining of `public static final` primitives/Strings), `Exceptions` (for `options strictsignal` checked-exception validation), `InnerClasses` (mapping `Outer$Inner` static nested classes to `Outer.Inner`), and `ACC_VARARGS` (`0x0080`).
5. **Session & Disk Summary Cache:** Parsed class contracts are cached in memory by binary name (`java/sql/Connection`) to guarantee $\alpha \le 1.15$ compilation scaling across large compilation units.

---

## 3. Runtime Transport Interface (`.nrxrt..JvmTransport`)

Both AOT (`llnemit`) and dynamic (`llndynamic`) backends target a single pure-Rexx Level B `.interface` in `runtime/nrxrt_jvm.crexx`. External JVM objects live in `nrxrt._heap` with concrete RTTI flag ` NRX_TYPE_JVM_PROXY` and a 64-bit remote object handle ID:

```rexx
options levelb
namespace nrxrt expose JvmTransport

JvmTransport: interface
  start: method = .int
    arg classpath = .string, jvm_opts = .string[]
  resolveClass: method = .int
    arg binary_name = .string
  resolveMember: method = .int
    arg class_tok = .int, member_kind = .int, name = .string, jni_desc = .string
  newObject: method = .binary
    arg ctor_tok = .int, packed_args = .binary
  invoke: method = .binary
    arg member_tok = .int, jvm_obj_handle = .int, packed_args = .binary
  getField: method = .binary
    arg field_tok = .int, jvm_obj_handle = .int
  setField: method = .binary
    arg field_tok = .int, jvm_obj_handle = .int, packed_val = .binary
  releaseHandles: method = .void
    arg jvm_obj_handles = .int[]
  shutdown: method = .void
```

- `member_kind`: `1 = constructor`, `2 = static_method`, `3 = virtual_method`, `4 = interface_method`, `5 = static_field`, `6 = instance_field`.
- Resolved `class_tok` and `member_tok` integers are cached lazily per call site on first execution.

---

## 4. Default Out-of-Process Binary-IPC Transport (`JvmIpcTransport`)

```mermaid
sequenceDiagram
  participant RXVM as "RXVM (rxbvm / rxtvm + nrxrt)"
  participant IPC as "NRXJ v1 Binary Pipe / Socket"
  participant JVM as "nrx-jvm-helper.jar (Child java Process)"

  RXVM->>IPC: OP_RESOLVE_MEMBER (class="java/util/zip/CRC32", "update", "([BII)V")
  IPC->>JVM: Lookup MethodHandle & assign member_tok=42
  JVM-->>IPC: RES_OK (member_tok=42)
  IPC-->>RXVM: Cache member_tok=42 at call site

  RXVM->>IPC: OP_INVOKE (tok=42, recv=7, args=[TAG_BYTE_ARRAY...], piggbacked_releases=[5,6])
  IPC->>JVM: Free refs [5,6], invoke MethodHandle, encode return/exception
  JVM-->>IPC: RES_VALUE (TAG_VOID) or RES_EXCEPTION (class, msg, stack)
  IPC-->>RXVM: Unpack result or signal mapped Throwable
```

### 4.1 `NRXJ` v1 Wire Framing Protocol
All messages between `JvmIpcTransport` and `nrx-jvm-helper.jar` use deterministic little-endian binary frames:

```text
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|   'N' (0x4E)  |   'R' (0x52)  |   'X' (0x58)  |   'J' (0x4A)  |
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|  version = 1  |    opcode     |             flags             |
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|                            req_id                             |
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|                         payload_bytes                         |
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|                 piggybacked_release_count (u16)               | ...
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
```

#### Value Serialization Tags (`u8`)
| Tag | Payload Layout | Notes |
| --- | --- | --- |
| `0x00` (`TAG_NULL`) | 0 bytes | `null` reference |
| `0x01` (`TAG_BOOL`) | `u8` (`0` or `1`) | `boolean` |
| `0x02` (`TAG_BYTE`) | `i8` | `byte` |
| `0x03` (`TAG_SHORT`) | `i16 LE` | `short` |
| `0x04` (`TAG_CHAR_U32`) | `u32 LE` | Validated Unicode scalar (see §6) |
| `0x05` (`TAG_INT`) | `i32 LE` | `int` |
| `0x06` (`TAG_LONG`) | `i64 LE` | `long` |
| `0x07` (`TAG_FLOAT`) | `f32 IEEE-754 LE` | `float` |
| `0x08` (`TAG_DOUBLE`) | `f64 IEEE-754 LE` | `double` |
| `0x09` (`TAG_UTF8_STRING`) | `u32 byte_len` + strict RFC 3629 UTF-8 bytes | `java.lang.String` |
| `0x0A` (`TAG_REXX_DEC`) | `u32 byte_len` + UTF-8 canonical decimal text | `netrexx.lang.Rexx` <-> `BigDecimal`/`String` |
| `0x0B` (`TAG_JVM_REF`) | `u64 handle_id` + `u32 class_tok` | Remote JVM object in helper's `Long2ObjectMap` |
| `0x0C` (`TAG_NRX_CALLBACK`) | `u64 nrx_heap_id` + `u32 iface_id` | Dynamic `java.lang.reflect.Proxy` callback back into RXVM |
| `0x0D` (`TAG_BYTE_ARRAY`) | `u32 len` + raw `byte[len]` | Zero-overhead bulk byte transport |
| `0x0E` (`TAG_PRIM_ARRAY`) | `u8 elem_tag` + `u32 len` + packed elements | Bulk primitive array copy-in / copy-out |
| `0x0F` (`TAG_EXCEPTION`) | `TAG_UTF8_STRING class` + `TAG_UTF8_STRING msg` + `u64 jvm_exc_ref` + formatted trace | Translated into matching Level N `Throwable` subclass |

### 4.2 Lifecycle, Re-Entrant Callbacks & Garbage-Collection Hygiene
- **Lazy Startup:** The child `java -jar nrx-jvm-helper.jar` process is spawned only on the first executed external-JVM call site, not at program startup.
- **Re-Entrant Callbacks:** When a NetRexx class implements an external Java interface (e.g., `Comparator` or `Runnable`) and passes `this` to a Java method (`TAG_NRX_CALLBACK`), `nrx-jvm-helper` wraps it in a `java.lang.reflect.Proxy`. If Java invokes a method on that proxy while `OP_INVOKE` is awaiting a reply, the helper sends a nested `OP_CALLBACK_INVOKE` frame back to `JvmIpcTransport`'s waiting loop, which dispatches into the RXVM object and replies with `RES_CALLBACK_RETURN` before resuming wait for the outer `OP_INVOKE`.
- **Batched Handle Reclamation:** When `nrxrt._heap` sweeps unreachable `NRX_TYPE_JVM_PROXY` slots, their `u64 handle_id`s are queued into a pending release buffer and piggybacked onto the header of the next outgoing IPC request (or flushed via `OP_RELEASE_BATCH` when exceeding 256 handles), avoiding per-object finalizer round-trips.

---

## 5. Optional Desktop `rxpa_jvm` JNI Accelerator Trade-Offs

For latency-sensitive desktop workloads performing millions of tiny per-element Java calls where IPC pipe latency ($\approx 8\text{–}25\ \mu\text{s}$ per round-trip) would dominate, Stage 2 may optionally offer an explicit opt-in RXPA plugin `rxpa_jvm` (`--jvm-transport=jni`) implementing the exact same `.nrxrt..JvmTransport` interface via `JNI_CreateJavaVM` (`dlopen`ed at runtime so the binary never hard-links `libjvm`):

| Dimension | `JvmIpcTransport` (Mandatory Default) | `rxpa_jvm` In-Process JNI (Optional Opt-In) |
| --- | --- | --- |
| **ASan / LSan Sanitizer Gates (`tools/asan-run.sh`)** | **100% clean:** RXVM process remains pure C/Rexx with zero HotSpot signal or leak interference. | **Incompatible without suppressions:** HotSpot `SIGSEGV` handlers and internal JIT leaks conflict with ASan/LSan (`AGENTS.md` forbids unapproved suppressions). |
| **Crash & Memory Isolation** | Child JVM OOM or native JNI crash cannot corrupt RXVM memory; translates to clean `IOException` / `Error`. | Fatal JVM/JNI fault terminates the host RXVM process immediately. |
| **Per-Call Latency** | $\sim 10\text{–}25\ \mu\text{s}$ (OS pipe round-trip; mitigated by bulk `byte[]`/array transfers). | $\sim 0.15\text{–}0.5\ \mu\text{s}$ (direct `Call*MethodA`). |
| **Multi-VM Threading (`rxbvm` / `rxtvm`)** | Multiplexed cleanly over locked request framing without JNI thread attachment hazards. | Every OS thread must call `AttachCurrentThread` / `DetachCurrentThread` carefully around callbacks. |
| **Build & Packaging** | Zero C compiler or JDK headers needed (`nrx-jvm-helper` is a ~15 KiB standalone `.jar`). | Requires `jni.h` during optional plugin build and matching CPU-architecture `libjvm` at runtime. |

**Engineering Recommendation:** Implement and qualify `JvmIpcTransport` first in Stage 2. Consider `rxpa_jvm` only if a concrete measured post-Stage-2 workload proves IPC latency is an actual bottleneck after batching.

---

## 6. RFC 3629 UTF-8 `<->` UTF-16 / `char` Boundary Marshaling Invariants

Because RXVM uses UTF-8 `.string` + UTF-32 `char` (`0..0x10FFFF` \ `0xD800..0xDFFF`) while the JVM uses UTF-16 `String` + 16-bit `char` (`0x0000..0xFFFF`), the Stage 2 bridge enforces four strict, symmetric boundary rules:

1. **Strings (`TAG_UTF8_STRING`):**
   - **RXVM -> JVM:** RXVM `.string` is already valid RFC 3629 UTF-8. Its raw UTF-8 bytes are written directly to the frame (`0` transcoding on RXVM); `nrx-jvm-helper` decodes with `StandardCharsets.UTF_8.newDecoder()` (`CodingErrorAction.REPORT`), turning 4-byte supplementary scalars (`F0 9F 99 82`) into valid JVM UTF-16 surrogate pairs (`\uD83D\uDE42`).
   - **JVM -> RXVM:** `nrx-jvm-helper` encodes JVM `java.lang.String` using `StandardCharsets.UTF_8.newEncoder()` with `CodingErrorAction.REPORT`.
     - Valid surrogate pairs (`\uD83D\uDE42`) encode to valid 4-byte RFC 3629 UTF-8 (`F0 9F 99 82`), arriving on RXVM as a single supplementary scalar (`length() == 1`, `codePointAt(0) == 0x1F642`).
     - Any **unpaired UTF-16 surrogate** (`0xD800..0xDFFF`) returned inside a broken JVM `String` fails closed immediately inside the encoder, returning `TAG_EXCEPTION (java.nio.charset.MalformedInputException)` rather than poisoning RXVM `.string` memory.
2. **Single `char` Values (`TAG_CHAR_U32` <-> 16-bit JVM `char`):**
   - **ASCII & BMP non-surrogates (`0x0000..0xD7FF`, `0xE000..0xFFFF`):** Marshal losslessly in both directions.
   - **RXVM supplementary `char` (`0x10000..0x10FFFF`) -> JVM `char` parameter:** Cannot fit in a 16-bit JVM `char` without silent truncation or surrogate corruption; fails closed before dispatch with `IllegalArgumentException("Supplementary Unicode scalar U+... cannot narrow to 16-bit JVM char; pass String or int codePoint")`.
   - **JVM `char` return in `0xD800..0xDFFF` -> RXVM `char`:** Fails closed at the transport boundary with `IllegalArgumentException("Unpaired UTF-16 surrogate U+D... returned from JVM char method")`.
3. **`char[]` Arrays:**
   - Marshaled via `TAG_UTF8_STRING` (or validated `u32[]` scalar array): a JVM `char[]` containing valid UTF-16 surrogate pairs decodes to the corresponding Level N UTF-32 `char[]` of Unicode scalars; unpaired surrogates in a `char[]` fail closed unless transferred explicitly as raw `short[]` / `byte[]`.
4. **Raw Binary Data (`byte[]`, `ByteBuffer`):**
   - Transferred completely untouched via `TAG_BYTE_ARRAY` with zero encoding assumptions.
