# rxAppleEvents implementation specification for cRexx

**Target** — the current checkout of `crexx-fork` on macOS  
**Primary acceptance case** — create, save and reopen an editable Keynote presentation from a Level G cRexx program.

## 1. Assignment for Codex CLI

Implement milestones 1–3 below in this checkout, including the build, installation, examples, documentation and tests. Continue through verification. Treat the examples as proposed public interfaces. Reconcile syntax and internal APIs with the checked-out branch. Report any user-visible differences and the reason for each.

Use the existing cRexx ADDRESS mechanism. Keep application-specific commands in AppleScript and cRexx examples. The native provider must work with a newly installed scriptable macOS application without recompilation. No OfficeCLI, PowerPoint conversion, Python, GUI scripting or external automation server is needed.

### Inspect the checkout first

Read applicable `AGENTS.md` files, check the working tree and preserve unrelated changes. Locate the following before editing.

```sh
git status --short
git ls-files | grep -Ei 'rxsqlite|rxpa|rxvmplugin|address' | head -150
git grep -inE 'rxsqlite_address|addresscall\(|address sqlite' | head -100
git grep -inE 'OBJC|Foundation.framework|find_library.*Foundation' -- '*CMakeLists.txt' '*.cmake'
```

Trace one installed environment from its Level G declaration through command dispatch, exposed host bindings, output redirection, return code and `addresscall()`. Trace one native provider through initialization, registration, memory ownership, session teardown, CMake, packaging and tests. Prefer `rxsqlite_address` and `rxsqlite` where present. Use the closest local equivalents if this branch differs. Record the actual reference paths in the completion report.

Keep the compiler and VM unchanged when the existing extension interfaces suffice. Never intercept unknown ADDRESS names globally. If a desired convenience syntax needs a language change, ship the working generic form and document the limitation.

## 2. Public contract

Use `rxappleevents` for the native provider and `rxappleevents_address` for the Level G module, adjusted for local naming conventions. The expected invocation is

```sh
crexx -l rxappleevents_address keynote.crexx
```

Provide the generic environment `APPLEEVENTS` plus the `KEYNOTE`, `PAGES` and `NUMBERS` aliases using the repository's existing registration mechanism. Register aliases only when the mechanism permits and names are free. All aliases share one implementation. Each has independent target, pending batch, result and diagnostics per VM session.

### First smoke test

```rexx
options levelg
options comments_dash

address appleevents "APPLICATION Keynote"
if rc <> 0 then do
    say addresscall("appleevents", "error")
    exit 1
end

address appleevents "count documents" output n
if rc <> 0 then do
    say addresscall("appleevents", "error")
    exit 1
end
say "Open Keynote presentations" n
```

The equivalent short form is `address keynote "count documents" output n`. Check the actual type of an OUTPUT destination on this branch and adapt the runnable examples if it captures lines in a collection. Include `options comments_dash` in every cRexx source. Verify the syntax for combining options locally.

### Commands

Recognize control words case-insensitively only when the whole trimmed command matches the grammar. Preserve the original source for all AppleScript lines. The target persists until explicitly changed or the environment is destroyed.

| Command | Semantics |
| --- | --- |
| `APPLICATION <name>` | Select an installed application by display name, taking the entire trimmed remainder, including spaces. Generic environment only. |
| `APPLICATION ID <bundle-id>` | Select by bundle identifier. Generic environment only. |
| `BEGIN` | Start collecting source lines for the selected target. |
| `EXECUTE` | Consume a valid, nonempty batch before invoking it. A failed invocation still consumes the batch. |
| `CANCEL` | Discard a pending batch without sending an event. |
| `SCRIPT <source>` | Treat the remainder literally as AppleScript even if it matches a control word. Host binding rules still apply. |
| Any other nonempty line | Execute in the application's tell block, or append it to the batch. |

Resolve names through macOS application lookup and use the resolved bundle ID in generated source. Reject missing, ambiguous or malformed targets. Do not select an arbitrary match. A failed selection leaves the previous target unchanged. Reject changing targets inside a batch, starting a second batch, executing an empty batch, or executing/cancelling without a batch. Invalid control operations leave the pending batch intact. A batch invalidated by a binding error accepts only CANCEL. Reject execution without a selected target. An alias starts with its application selected and resolves it lazily.

Success returns RC 0. Control commands and queued lines produce no output. Each immediate command is a separate script. AppleScript local variables survive only within one batch. A batch supplies no rollback. Earlier changes may persist after an error. Never retry a potentially mutating event automatically.

## 3. Keynote acceptance example

Turn this design example into an executable repository example. Supply an unused absolute output path through the local command-line argument convention. Reject a missing argument or existing destination. Use a fresh private temporary directory in tests. Bind the path as data.

```rexx
options levelg
options comments_dash

parse arg destination
heading = 'The cRexx Project'
author = 'René Vincent Jansen'
secondTitle = 'Compiler, assembler and virtual machine'

address keynote
"BEGIN"
"set deckRef to make new document"
"tell deckRef"
"set title showing of slide 1 to true"
"set object text of default title item of slide 1 to ${heading}"
"set body showing of slide 1 to true"
"set object text of default body item of slide 1 to ${author}"
"set detailSlide to make new slide at end of slides"
"set title showing of detailSlide to true"
"set object text of default title item of detailSlide to ${secondTitle}"
"end tell"
"save deckRef in (POSIX file ${destination})"
"return count of slides of deckRef"
"EXECUTE" output slideCount

if rc <> 0 then do
    say addresscall("keynote", "status") addresscall("keynote", "error")
    exit 1
end
say "Slides saved" slideCount
```

Check the installed Keynote dictionary and run this against the local version. Verify placeholder visibility, the first slide created by default, insertion order and save syntax. Prefer layouts already present in the document over localized names such as “Title & Bullets”. If necessary, use a known test template and explain how to supply it. Check RC after each command that can fail in the shipped example, including queueing. Cancel an incomplete batch after preserving diagnostics.

Keep the document reference returned by `make new document`. Never save or close whichever document happens to be frontmost. Add a separate loop example that generates one slide each for rxc, rxas, rxvm, RXPA and LLVM using bound titles in a single batch. The interactive example may leave its new deck open. The test must close only its own deck, reopen the saved file, assert two slides and read back both titles and the author. Confirm that these are editable text items. Close the reopened test document. Do not quit Keynote.

## 4. Native implementation

### Milestone 1 — execution engine and provider

Use an Objective-C translation unit compiled under ARC with a narrow C boundary compatible with the local RXPA headers. Follow repository conventions for static and dynamic registration. Keep Foundation objects private to Objective-C. Link Foundation and the frameworks actually needed for application lookup and Apple Event constants. Use an autorelease pool per operation.

Suggested internal operations are `resolveTarget`, `compile`, `invoke`, `decodeReply` and `release`. These are responsibilities, not assumed RXPA symbols. Expose a minimal provider call for executing a target, source and ordered text arguments, plus access to results and diagnostics. Reuse existing provider data types and ownership conventions. Do not expose raw pointers as cRexx strings.

1. Validate source and arguments using explicit lengths and UTF-8 conversion. Preserve Unicode, empty values and line breaks. Reject unsupported embedded NULs explicitly if any layer cannot carry them.
2. Generate one AppleScript handler around the command or joined batch. Use a validated bundle ID in the literal tell target so the compiler can resolve the application's terminology.
3. Compile with `NSAppleScript` and capture the error dictionary. Invoke the handler using `executeAppleEvent:error:` with an AppleScript subroutine event. Use the SDK constants `kASAppleScriptSuite`, `kASSubroutineEvent`, `keyASSubroutineName` and `keyDirectObject`. Pass the lowercase handler name and a list of argument descriptors in binding order. Check the installed SDK headers.
4. Decode the reply before releasing Objective-C temporaries. Use RXPA-owned storage or copy according to the host ABI. Clean up on all exit paths. Keep no global mutable last-result buffer.
5. Execute AppleScript on the macOS main thread. If the calling VM runs elsewhere, use an existing proven main-thread dispatcher only when the main run loop is serviced. Otherwise return a documented unsupported-thread error promptly. Never blindly dispatch synchronously to a blocked CLI main thread. Verify the ordinary CLI execution path works. If it runs off-main with no dispatcher, use a small native helper running on its own main thread with length-delimited IPC and equivalent error handling.

Use a finite AppleScript timeout for application events and preserve timeout errors. A timeout does not establish whether the application completed a change. Do not describe it as a hard execution limit for arbitrary AppleScript.

### Milestone 2 — ADDRESS dispatch and bindings

Implement control parsing, batch state, alias registration, output and `addresscall()` in the Level G layer as far as the existing APIs permit. Reuse the repository's host-variable exposure mechanism.

For `${name}` in AppleScript code, capture the scalar text value when the line is submitted. Each occurrence gets its own ordered argument, even when the same variable changes between loop iterations. Reject unavailable bindings before invoking the script. On a queueing error discard the offending line, mark the batch invalid and require CANCEL before further execution. Do not execute a partial batch.

Replace placeholders with generated handler parameter identifiers, never with the data itself. Avoid collisions with source identifiers. Recognize placeholders only outside AppleScript strings, quoted identifiers and comments, tracking multiline lexical state across queued lines. Account for escaped quotes, line comments and nested block comments. Verify what the existing host binding layer passes through before adding a scanner. Do not claim literal preservation unless tested.

For a bound title, the generated handler should have this shape.

```applescript
on rxinvoke(rxarg1)
    tell application id "com.apple.iWork.Keynote"
        set object text of default title item of slide 1 of front document to rxarg1
    end tell
end rxinvoke
```

Use the resolved ID at runtime. The example illustrates parameter passing only. For ordinary queries such as `count documents`, verify the handler returns the last command's value. Support explicit `return` in batches. Treat the script itself as trusted executable code. Binding protects data values and does not sandbox the script.

### Results and diagnostics

| Operation | Required behaviour |
| --- | --- |
| `OUTPUT` | Route the successful scalar result through normal ADDRESS output, without writing directly to stdout. |
| `addresscall(env, "result")` | Return the last successful execution's scalar text until the next command. |
| `addresscall(env, "status")` | Return the most recent command status. |
| `addresscall(env, "error")` | Return readable diagnostic text, empty after success. |
| `addresscall(env, "bundleid")` | Return the resolved target ID or empty when unresolved. |
| `addresscall(env, "version")` | Return the provider version without starting the target. |

Diagnostic queries must leave stored status, result and error intact. Clear stale results on a new command. Preserve text exactly subject to documented ADDRESS line handling. Render integers in decimal, booleans as `1` or `0`, and reals with locale-independent formatting. Missing value or no value produces no output. Distinguish an empty text result from a failed invocation. For lists, records and object specifiers, report the descriptor type and a clear unsupported-result diagnostic. Avoid silently returning empty text. For mutating commands that return objects, document how to use a batch ending in an explicit scalar return.

Preserve signed AppleScript error numbers where RC permits. If the host imposes a different range, document the mapping and expose the original number via `addresscall(env, "errornumber")`. Use a separate documented local error category for malformed commands, missing bindings, unsupported descriptors and thread errors. Include the failing phase and Apple's message. Map source ranges back to batch line numbers where available, accounting for the generated wrapper and Unicode offsets. Never include bound data in routine trace output.

| Native error | Interpretation |
| ---: | --- |
| -128 | User cancelled |
| -1708 | Event was not handled |
| -1712 | Event timed out |
| -1728 | Requested object could not be found |
| -1743 | Automation access denied |

### Milestone 3 — build, packaging and verification

Gate Objective-C language enablement, frameworks, provider, aliases, install rules and tests on the macOS target. Follow the repository's existing macOS checks and exclude iOS and WebAssembly cross-builds. Do not require an Objective-C compiler on Linux or Windows. Ensure the provider resolves from an installed tree outside the checkout. Include native linkage metadata if the branch supports native executables. Test both interpreted and native modes where available.

Document the exact local build, install and invocation commands, the first-use Automation prompt, the responsible host application and System Settings → Privacy & Security → Automation. Explain when a packaged host needs `NSAppleEventsUsageDescription` and the hardened-runtime Apple Events entitlement. Do not change global signing settings, reset permissions or request Accessibility for normal Apple Events.

## 5. Acceptance tests

Keep unattended tests independent of installed iWork applications and permission prompts. Use a fake execution adapter to inspect generated source and descriptors where needed. Exercise real Foundation compilation and invocation with a target-free test handler on macOS.

| Test | Pass condition |
| --- | --- |
| Scalar execution | A handler returning `6 * 7` yields RC 0 and `42`. Text, false, zero, empty and missing have distinct expected behaviour. |
| Data binding | Round-trip quotes, backslashes, newlines, `René`, emoji and apparent AppleScript commands verbatim. Bound values never appear in generated source. |
| Lexical handling | Literal placeholders in quoted text and comments remain unchanged. Missing variables fail before invocation. |
| Batch snapshots | Queue a loop with three values of one variable. The handler receives all three in order. |
| Batch lifecycle | Nested BEGIN, empty EXECUTE, CANCEL and target changes behave as specified. Failed execution consumes the batch. No automatic replay. |
| Diagnostics | Syntax error, simulated denial, timeout and unsupported reply produce distinct diagnostics. Querying the error twice preserves it. A later success clears it. |
| Isolation | Interleaved environments and two VM sessions retain independent state. Teardown frees pending buffers. An unsupported worker fails without hanging. |
| Packaging | Run from a clean directory using the installed module. Non-macOS configuration has no Apple framework dependency. |
| Keynote integration | An opted-in local run saves and reopens the two-slide deck and validates its editable text. Other open documents remain untouched. |
| Generic dispatch | An opted-in read-only query to another installed scriptable app works without native code changes. |

Register interactive tests separately using the project's test conventions. Default them off. Report absent applications, missing permissions and unavailable platforms as skipped or blocked with reasons. Never count them as passes. Use only disposable test files and remove only resources created by the test.

## 6. Follow-on work

Leave these extensions for separate changes once the baseline passes.

1. Add compiled script handles using session-owned opaque `.binary` resources where supported. Cache by target, source and parameter signature, excluding data values. Define eviction and invalidation.
2. Add structured descriptor conversion for lists and records with explicit type and size limits. Define an object-reference lifetime model before exposing object handles.
3. Add dictionary discovery and an `rxsdef` generator for optional Level B wrappers. Inspect installed terminology with `sdef /Applications/Keynote.app`, adjusting the path for the installed app. Follow InitialCaps class names, lowerCamel methods and `.ClassName()` factories.
4. Consider a direct Apple Event backend for measured bottlenecks. Keep the public ADDRESS contract stable.

## 7. Completion report

List changed paths, the repository patterns reused, build and test commands, pass/fail/skip counts, and any unverified behaviour. Include the shortest working Keynote example and how to reproduce the installed-tree test. Distinguish verified runtime behaviour from design assumptions. Summarize any differences from this specification.

## Reference material

- [Upstream cRexx SQLite provider and ADDRESS module](https://github.com/adesutherland/CREXX/blob/master/docs/books/crexx_library_reference/rxsqlite.md) — compare with the current fork.
- [Apple NSAppleScript](https://developer.apple.com/documentation/foundation/nsapplescript) and [handler invocation](https://developer.apple.com/documentation/foundation/nsapplescript/executeappleevent(_:error:)).
- [Apple NSAppleEventsUsageDescription](https://developer.apple.com/documentation/bundleresources/information-property-list/nsappleeventsusagedescription).
- [Keynote slide creation](https://iworkautomation.com/keynote/slide-make.html) and [saving presentations](https://iworkautomation.com/keynote/document-save.html). The installed dictionary and live tests settle version-specific differences.
