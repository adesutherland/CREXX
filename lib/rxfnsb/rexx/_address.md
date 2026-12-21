## Level B ADDRESS environment protocol

`_address.crexx` is the Level B runtime protocol behind the `ADDRESS`
statement, ADDRESS function calls, host callbacks, redirects, and variable
writeback. It is not the Classic Level C `ADDRESS()` query BIF; that separate
contract is documented in `lib/rxfnsc/address.md`.

## Main surfaces

The module provides four related layers:

1. `addressdriverregistry` normalizes driver names, aliases, and prefixes and
   resolves a requested environment to its registered driver.
2. `addressstem`/`standardaddressstem` and
   `addresssandbox`/`standardaddresssandbox` provide normalized key/value
   stores. Their `next(cursor)` cursor is an `.int`; zero starts iteration.
3. `addressbinding`, `addressrequest`, `addressresponse`,
   `addressfunctionrequest`, and `addressfunctionresponse` carry commands,
   functions, redirects, sandbox data, exposed values/stems, return codes, and
   diagnostics.
4. `_address*`, `_new_address_environment`, `_ensure_address_environment`,
   `_register_address_environment`, and `_set_address_environment` construct,
   dispatch, register, and select environment implementations.

Environment names and sandbox/stem keys are stripped and uppercased for
lookup. Commands, values, diagnostics, redirect resources, and provider data
remain strings. Counts, indexes, return codes, binding slots, and iteration
cursors use `.int` at the Level B boundary.

`addressredirect.input_binary(bytes)` snapshots exact binary input. It leaves
line terminators untouched, including an absent final newline, and preserves
embedded NUL and non-text bytes for byte-oriented providers. The existing
`input_string` and `input_array` factories retain their line-oriented behavior
and append a newline after each input string or array element.

The request/response, binding, standard sandbox, and standard stem class
attribute order is part of the native VM bridge ABI in `interpreter/rxvml.c`.
Keep the declarations in metadata name order, with the extension fields
last. The C compiler sorts by name and the promoted Level B compiler uses
declaration order. Both must produce the same slots for existing callers.
The native trampolines borrow the request and expose the response. During
command dispatch, copies of the request share the controller's output and
error endpoints through borrowed byte streams. Every explicit flush reaches
the endpoint. The dispatcher flushes on return if the provider has not
flushed or has written more bytes since its last flush. The borrowed streams
expire when the command returns.

Registration accepts both the fully qualified
environment type and the older short spelling. It invokes the provider once.
Stem writeback uses an exposed destination. Pass an `.addressstem` variable
to `_address_apply_response_stem` or the original `.addressrequest` variable
to `_address_apply_response_request_stem` so updates reach the caller.

## Direct processes and borrowed byte streams

An exposed scalar supplies a child environment entry under its external
alias or, by default, its Rexx name. The override applies to that launch
only. Only `CREXX` also receives the scalar and stem bindings for command
anchors. Other process modes require an empty `bindings` vector.

`processrun(executable, arguments, ?stdin, ?stdout, ?stderr, ?working_directory) -> .int` submits
an exact argv vector through ADDRESS's existing child-process and byte-channel
provider. An empty vector has no arguments; it does not reparse the executable
as command text. Normal completion returns the child exit status, including
nonzero status. Omitted redirect objects inherit OS streams. Paths/argv cannot
contain NUL; the shared provider refuses them before launch. Launch, resource,
cancel and channel failures raise CHANNEL_ERROR after controller cleanup.
No shell parsing or routine-result stdout capture is introduced.

### Child working directory

Omitting the last argument inherits the active logical directory, falling
back to the host directory. Supply a path to change only the launched
child's directory. Prefer absolute paths, especially on workers with a
logical directory of their own. For example, with `import _rxsysb` and
an existing `work` directory, this runs a tool with inherited streams.

```rexx
args = .string[]
args[1] = "chapter.tex"
status = _rxsysb..processrun("xelatex", args, , , , work)
```

The same setting is available through the normalized sandbox key
`WORKING_DIRECTORY` for `CREXX run`, `PATH`, `SYSTEM`, `COMMAND`, `CMD`
and `SHELL`. Where the frontend supports the `SANDBOX` clause, use it
with the command.

```rexx
box = .standardaddresssandbox()
call box.set("WORKING_DIRECTORY", work)
address crexx "run :argv[]" sandbox box
```

The `addressrequest` methods `set_working_directory(path)`,
`get_working_directory()`, `has_working_directory()` and
`clear_working_directory()` use that same key in the owned or borrowed
sandbox. Clearing restores inheritance. Only the key is normalized.
The path retains its spaces and case. The setting does not change what
the `CREXX pwd` builtin reports for the calling worker.

An explicitly empty path, an embedded NUL, a missing directory or a file
in place of a directory fails the launch. Direct calls raise `CHANNEL_ERROR`.
ADDRESS returns a `FAILURE` response with a nonzero return code and a
diagnostic. The controller releases its child and stream handles before
returning or propagating the signal.

`addressbytestream` implements `input_snapshot() -> .binary`,
`append_bytes(bytes: .binary)` and `finish()`. The factories
`addressredirect.input_stream(provider)` and `.output_stream(provider)` bridge
borrowed services to the same bounded input snapshot and byte drains. Output
chunks retain all bytes. Providers own complete writes/EOF/error/flush behavior;
finish must not close a caller-owned stream. `active()` distinguishes a real
endpoint from `.none()`; source-level explicit NORMAL provenance belongs to
the caller's command state. Existing output string/array adapters retain their
accumulation and finish behavior.

Function responses now expose `has_result()` and `clear_result()` separately
from `get_result()`. Their factory and `set_result()` mark a present result,
including empty text. The late presence field preserves the prior five physical
attributes. Legacy native callbacks keep always-present semantics; the additive
length-bearing native callback API preserves actual result presence and NUL.

## Errors

Invalid programmer arguments are reported with the `INVALID_ARGUMENTS`
signal. In particular, driver and environment names must not be blank, and a
stem binding count passed to the native spawn bridge must not be negative.
Runtime provider failures remain `addressresponse` or
`addressfunctionresponse` values with a return code, condition name, and
optional diagnostics.

An unknown command environment produces a failure response; it is not an
argument-type error.

## Examples

The following operations do not launch an external command:

```rexx
registry = .addressdriverregistry()
call registry.add("openai", "gpt", "gpt_")
say registry.lookup("gpt_4_1")  /* OPENAI */

sandbox = .standardaddresssandbox()
call sandbox.set("Mode", "safe")
say sandbox.get("MODE")         /* safe */
say sandbox.next(0)             /* MODE */
```

To handle a bad name:

```rexx
do
  call _set_address_environment("")
on signal invalid_arguments as problem
  say problem.name()             /* INVALID_ARGUMENTS */
end
```

## Performance notes

Registry entries and stored keys are normalized on insertion. Lookups
normalize the search key once and compare it with the stored normalized keys;
they do not repeatedly strip and uppercase every stored entry. Updating an
existing sandbox or stem entry reuses the normalized key rather than
normalizing it again. The current registries are compact arrays, so lookup is
linear in the number of registered entries and performs no per-entry
normalization or object allocation.

## Coverage

`lib/rxfnsb/tests_functional/ts_address_protocol.crexx` covers the pure Level B
protocol in optimized and unoptimized modes: registry aliases/prefixes,
typed cursors, normalization, drop/iteration, request/response objects,
sandbox/stem/scalar writeback, exact binary input, function requests, environment selection,
unknown-environment responses, and signal errors. The existing
`ts_address.crexx`, `ts_address_crexx.crexx`, compiler ADDRESS cases, and native
host callback tests cover execution integration. The driver test
`crexx_process_runtime` checks overlapping launches, directory inheritance,
failure and recovery on the same VM.
