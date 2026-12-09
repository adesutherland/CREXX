# cREXX Mobile for iOS

A SwiftUI app that runs RXBIN programs on iPhone and iPad with the compact
`rxlean` VM (with all 6 capability bands enabled: `CORE`, `DECIMAL`, `FS_IO`,
`NET_TLS` via `Network.framework`, in-process `pthread` `CONCURRENCY`,
`REFLECTION`, and `CLOCK`), an ANSI/xterm terminal model and a touch-aware
`rxconsole` provider. All of the interpreter, terminal and console logic is
the shared C core in [`../common`](../common) (also used by Android); this
directory only contains the iOS shell.

## Build and run

Prerequisites: Xcode (license accepted, iOS Simulator runtime installed),
CMake ≥ 3.22, Ninja, [XcodeGen](https://github.com/yonaskolb/XcodeGen), and a
built host cREXX tree (default `<repo>/cmake-build-release`, targets `rxc rxas
rxlink library classlib console`). The host tools compile and embed the showcase.

```sh
cd ports/mobile/ios
./build-core-xcframework.sh          # -> build/CrexxMobileCore.xcframework
xcodegen generate                    # -> CrexxMobile.xcodeproj (generated)
open CrexxMobile.xcodeproj           # or build from the command line:
xcodebuild -project CrexxMobile.xcodeproj -scheme CrexxMobile \
  -sdk iphonesimulator -destination 'platform=iOS Simulator,name=iPhone 17' \
  -derivedDataPath build/DerivedData build
```

`build-core-xcframework.sh` honours `CREXX_HOST_BUILD_DIR`, `CONFIG`
(default `Release`) and `DEVELOPER_DIR`; `--clean` rebuilds from scratch. The
scheme also has a build pre-action that runs the script when the xcframework
is missing (a target script phase would form a dependency cycle with Xcode's
ProcessXCFramework step). Simulator builds are unsigned
(`CODE_SIGNING_ALLOWED=NO`); for a device, choose a development team in the
target's Signing settings.

Reproducible simulator run (Debug builds only): launch with `-CrexxAutoDrive`
(optionally `-CrexxAutoDriveHold <seconds>`). The app then types `Adrian` +
Enter, taps **Decimal** and **Quit** through the same input API as a user and
prints `CREXX_AUTODRIVE|stage=selftests|console|decimal|finished` markers plus
the screen text, holding each stage so screenshots can be taken:

```sh
xcrun simctl install booted build/DerivedData/Build/Products/Debug-iphonesimulator/CrexxMobile.app
xcrun simctl launch --console-pty booted org.crexx.mobile -CrexxAutoDrive
xcrun simctl io booted screenshot shot.png
```

## Architecture

| Layer | File | Role |
|-------|------|------|
| C core | `CrexxMobileCore.xcframework` | `crexx_mobile_core` + `librxlean` merged with `libtool -static`, headers `crexx_mobile_host.h`, `crexx_ansi_term.h`, Clang module `CrexxMobileCore`. Built per SDK (iphoneos arm64; iphonesimulator arm64 + x86_64), deployment target iOS 16. |
| VM wrapper | `CrexxMobile/MobileVM.swift` | `ObservableObject` owning one `CrexxMobileHost`. The VM runs on the host's own pthread; Swift only calls the thread-safe C API from the main thread. A `CADisplayLink` polls `crexx_mobile_host_generation()` and state, and takes a snapshot (cells + `CrexxAnsiInfo`) only when something changed. Handles start/stop/restart, `.rxbin` modules, resize, bell haptics. A host whose program never reaches a safe point is replaced after 2.5 s on restart (the C host deliberately leaks it). |
| Renderer | `CrexxMobile/AnsiTerminalView.swift` | SwiftUI `Canvas`: resolved RGBA backgrounds (merged runs), same-style ASCII runs batched into one `Text`, other scalars drawn per cell and wide glyphs fitted to two cells (`WIDE_TRAILER` skipped), bold/italic/dim/underline/strike/hidden, block cursor, scrollback indicator. Box drawing (light/heavy/double) and block elements are drawn geometrically so frames join seamlessly. Cell size from `UIFont.monospacedSystemFont` metrics; cols/rows follow the view geometry (rotation, split view) and `resize` the host. Tap → `send_tap` + keyboard; vertical drag → `send_wheel` (scrollback outside rxconsole); pinch → font size (persisted). |
| Keyboard | `CrexxMobile/TerminalKeyboard.swift` | Invisible first-responder `UIView` implementing `UIKeyInput` with autocorrect/capitalisation/smart punctuation off. Text → `send_text`, Return → `Enter`, delete → `Backspace`, paste → `send_paste`. Hardware keys via `pressesBegan`: arrows, Esc, Home/End/PgUp/PgDn, Delete, Insert, F1–F12 with Shift/Alt/Ctrl, Ctrl-C → interrupt, Ctrl-letter → key event; arrow/page keys auto-repeat. Accessory bar: Esc, Tab, ^C, ←↑↓→, Home, End, PgUp, PgDn, hide. |
| App | `CrexxMobile/ContentView.swift`, `CrexxMobileApp.swift` | Navigation title from OSC title, state line (Running / Finished rc / Failed, console, grid), toolbar Open `.rxbin` (`fileImporter`, multi-select in load order), Stop, Run/Restart, Keyboard. Dark theme, safe-area aware, auto-starts the embedded showcase, failure banner, `onOpenURL` for `.rxbin` documents. DEBUG `-CrexxAutoDrive`. |

`project.yml` (XcodeGen) defines the `CrexxMobile` iOS 16+ app
(`org.crexx.mobile`, iPhone + iPad, all orientations), declares the
`org.crexx.rxbin` document type, and links `CrexxMobileCore.xcframework`
statically alongside Apple's `Network.framework` and `Security.framework`.

## Limitations

- Programs must be self-contained RXBIN 008 images (link with `rxlink …
  library.rxbin classlib.rxbin`; omit `-s` if the program uses `sourceinfo()`,
  `symbol()`, `value()`, or `TRACE` reflection), or several images selected
  together in load order. For App Store compliance, dynamic native plugins
  (`dlopen`) and child-process spawning (`.taskpool.process`) are disabled;
  in-process `pthread` worker pools (`.taskpool.local` / `DO PARALLEL`), TCP/TLS
  sockets (`Network.framework`), reflection (`METALOAD*`), file I/O, clock, and
  34-digit decimals are all enabled.
- Stop/Ctrl-C is delivered at VM safe points (output writes, `rxconsole.poll`).
  A tight loop that never reaches one cannot be stopped; Restart then
  abandons that host (its thread keeps running until the app exits).
- Input uses `UIKeyInput`, so IME composition (marked text, e.g. Japanese
  kana-kanji) and dictation are committed only when the system inserts text;
  there is no inline composition display.
- Text blink is drawn steadily; there is no text selection/copy from the
  terminal yet; VoiceOver reads the whole screen as one value.
- The VM thread is suspended with the app in the background; programs are
  not kept alive across termination.
- Glyphs absent from SF Mono come from system fallback fonts and are scaled
  to fit their cell span; exotic scripts may look narrow.
