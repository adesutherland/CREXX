# Apple Events from cREXX

[Getting started with Apple Events](appleevents.md) walks through the first query, batches and editable Keynote presentations.

This macOS plugin runs AppleScript commands through Level G
`ADDRESS`. The same provider handles any installed scriptable application.
Each environment keeps its own target, pending batch, result and diagnostics.

| Automatic | Original iWork edition | Creator Studio |
| --- | --- | --- |
| `KEYNOTE` | `KEYNOTECLASSIC` | `KEYNOTESTUDIO` |
| `PAGES` | `PAGESCLASSIC` | `PAGESSTUDIO` |
| `NUMBERS` | `NUMBERSCLASSIC` | `NUMBERSSTUDIO` |

Automatic aliases look up the original edition first, then Creator Studio,
then the application name. Explicit aliases use only their edition's
bundle ID. If that edition is missing or ambiguous, the command returns
-30006. Use the same alias throughout a batch and for its diagnostics.

```rexx
options levelg comments_dash
total = .string
address keynotestudio "count documents" output total
if rc <> 0 then do
  say addresscall("keynotestudio", "error")
  return 1
end
say addresscall("keynotestudio", "bundleid") total
```

For example, `KEYNOTECLASSIC` selects `com.apple.iWork.Keynote` and
`KEYNOTESTUDIO` selects `com.apple.Keynote`. Generic display-name selection
rejects ambiguous matches.

## Build and run

The main cREXX build includes Apple Events automatically when the target
system is Darwin (macOS). The normal install includes the Level G module,
the dynamic provider, its declarations and the static archive for native
programs. Other targets skip this plugin and its Objective-C requirements.

From the repository root, use your normal build directory in place of
`build`. The following commands install into a private staging directory.

```sh
cmake -S . -B build
cmake --build build -j4
ctest --test-dir build -R '^rxappleevents_' --output-on-failure
cmake --install build --prefix "$PWD/build/stage"
export PATH="$PWD/build/stage/bin:$PATH"
```

With the installed tools on PATH, run a program in your working directory
or package it as a native or forged executable.

```sh
crexx -l rxappleevents_address program.crexx
crexx -native -l rxappleevents_address program.crexx
./program
crexx --forge -l rxappleevents_address program.crexx
./program
```

### Standalone development

To build just this plugin against an existing cREXX build tree, put that
tree's `bin` on PATH. The standalone build needs its sibling `generated`
headers and this checkout's RXPA headers. From `lib/plugins/appleevents` run

```sh
cmake -S . -B build
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

The pure-Rexx test harness (`tests/run.crexx`) supports interpreted (`AE_NATIVE=0`),
`rxcpack` native (`AE_NATIVE=1`), and `rxforge` AOT (`AE_NATIVE=2`) execution
using `providers/rxappleevents.native.json` declarative framework metadata. Set
`AE_WORK` to an absolute, separate scratch directory for a concurrent run.

## Query and create presentations

```rexx
options levelg comments_dash
total = .string
address keynote "count documents" output total
if rc <> 0 then do
  say addresscall("keynote", "error")
  return 1
end
say "Open presentations" total
```

From `lib/plugins/appleevents`, the following commands send real events. Choose an unused absolute path
in a directory you control. The example checks for an existing file or
directory before sending the batch. This check cannot reserve the path.

```sh
crexx -l rxappleevents_address examples/count.crexx
crexx -l rxappleevents_address examples/keynote.crexx -args "$HOME/Documents/cREXX.key"
crexx -l rxappleevents_address examples/loop.crexx
```

The two-slide example keeps the document reference returned by Keynote.
The loop creates five slides in a new unsaved deck. Both leave the deck
open by default. They assume a new document starts with a slide and the
chosen theme provides title and body placeholders.

## Commands and bindings

* Select a target with `address appleevents "APPLICATION Keynote"` or
  `address appleevents "APPLICATION ID com.apple.iWork.Keynote"`.
  Selection persists across commands. A failed selection leaves the
  previous target intact. Lookup combines Launch Services and standard
  application directories and rejects detected duplicates. It cannot
  enumerate every unregistered copy outside these directories.
* Use a separate explicit `address keynote` clause for each line. Adjacent
  quoted clauses in this compiler can join a preceding expression.
  `BEGIN` starts a batch, `EXECUTE` consumes it, and `CANCEL` discards it.
  Empty execution and nested starts fail without losing queued lines.
  A binding error requires cancellation. Prefix a line with `SCRIPT ` to
  pass a control word through as AppleScript.
* In `address keynote "set x to ${title}"`, the provider snapshots the
  current scalar as a text argument. Initialize variables explicitly.
  The compiler auto-exposes anchors in literals before AppleScript parsing.
  It can supply an uninitialized variable's own name as its value, which
  the provider cannot distinguish from intentional text. A placeholder
  absent from the request fails. Strings, quoted identifiers and comments
  suppress substitution. Only trusted scripts should be executed.
* Check `rc` after every command. Retrieve `status`, `errornumber`, `error`,
  `result`, `bundleid` or `version` with `addresscall(env, query)`.
  Queries preserve state. Save diagnostics before cancelling. A fresh
  command clears the previous result. A string OUTPUT destination appends,
  so clear it before reuse. Boolean values become 1 or 0. Empty text and
  missing values add no characters. Failure has nonzero RC.
* Return a scalar explicitly after commands that create objects. Lists,
  records and object references produce a decode error. Earlier changes
  can persist after failure. Events have a 60-second AppleScript timeout.
  It does not bound arbitrary script execution. A timeout leaves the
  outcome uncertain. The provider never retries a mutation.

AppleScript failures retain their signed codes, including -128 for user
cancellation, -1708 for an unhandled event, -1712 for timeout, -1728 for
an object not found, and -1743 for Automation denial. Local errors use
-30001 for control operations, -30002 for bindings or invalid input,
-30003 for unsupported replies, -30004 for an unspecified script error,
-30005 for off-main execution, and -30006 for target or batch lookup.
The provider advertises `RXPA_PROCEDURE_CAP_SESSION_AFFINE | RXPA_PROCEDURE_CAP_MAIN_THREAD`
so worker-thread VM contexts fail fast (or dispatch through an embedder
main-thread executor) before invoking `NSAppleScript`. In `ADDRESS`
responses, application/script execution errors (`-128`, `-1708`, `-1728`,
`-30003`, `-30004`, and AppleScript compile/runtime codes) raise the
`"ERROR"` condition, while control, binding, thread-affinity, target-lookup,
permission, and transport failures (`-1712`, `-1743`, `-30001`, `-30002`,
`-30005`, `-30006`) raise `"FAILURE"`.

## Verification and permissions

Default tests use a separate test provider with a local AppleScript
handler and simulated denial and timeout. The real provider smoke tests
exercise registration, cancellation and lookup in interpreted, native
and staged configurations. The session test creates independent engine
instances and verifies worker rejection. No iWork applications are needed.

Enable the following checks only in an interactive macOS session with
Finder and both Keynote editions available. Use `-R "^rxappleevents_keynote_classic$"` or
`-R "^rxappleevents_keynote_studio$"` to test one installed edition. Each test creates a private
directory, saves and reopens its deck, reads both titles and the author
from editable text objects, closes its deck and removes the successful
fixture. Inspect the reported directory if a run fails.

```sh
cmake -S . -B build -DAPPLEEVENTS_LIVE=ON
ctest --test-dir build -R '^rxappleevents_' -L interactive --output-on-failure
cmake -S . -B build -DAPPLEEVENTS_LIVE=OFF
```

On first use macOS may ask whether the responsible host, such as Terminal,
may control the target. Review access in System Settings → Privacy &
Security → Automation. For packaged hosts include an
[Apple Events usage description](https://developer.apple.com/documentation/bundleresources/information-property-list/nsappleeventsusagedescription)
and enable the Apple Events entitlement for hardened runtime hosts that
send these events. No Accessibility-based GUI scripting is used.
