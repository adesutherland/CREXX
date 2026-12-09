# cREXX Mobile for Android

A Jetpack Compose Android application (`org.crexx.mobile`, minSdk 26 / targetSdk 35)
that embeds the single-threaded `rxlean` VM (`RXBIN 008`), the shared C99 UTF-8 /
ANSI / xterm terminal cell engine, and the static App-Store/Play-Store-safe
`rxconsole` provider from [`../common`](../common).

## Prerequisites

- JDK 21 (`JAVA_HOME=/opt/homebrew/opt/openjdk@21` on macOS Homebrew; Gradle 8.11 /
  AGP 8.7 requires JDK ≤ 23)
- Android SDK (`ANDROID_HOME`) with:
  - `platform-tools`
  - `platforms;android-35`
  - `build-tools;35.0.0`
  - `ndk;28.2.13676358`
  - `cmake;3.31.6`
- A built host cREXX SDK tree (`<repo>/cmake-build-release` by default, or pass
  `-PcrexxHostBuildDir=/path/to/build`) with targets `rxc`, `rxas`, `rxlink`,
  `library`, and `console` built so the showcase REXX image can be compiled and
  embedded during the native build.

## Build and run

```sh
# 1. Ensure host compiler/assembler/linker + library.rxbin exist:
cmake --build cmake-build-release --target rxc rxas rxlink library console

# 2. Build the debug APK (arm64-v8a + x86_64):
cd ports/mobile/android
export JAVA_HOME=/opt/homebrew/opt/openjdk@21
export ANDROID_HOME=/opt/homebrew/share/android-commandlinetools
./gradlew :app:assembleDebug

# 3. Install and launch on a connected device or booted AVD (e.g. crexx35):
"$ANDROID_HOME/platform-tools/adb" install -r app/build/outputs/apk/debug/app-debug.apk
"$ANDROID_HOME/platform-tools/adb" shell am start -n org.crexx.mobile/.MainActivity
```

## Architecture

| Layer | Path | Role |
| --- | --- | --- |
| JNI bridge | `app/src/main/cpp/CMakeLists.txt`, `crexx_mobile_jni.c` | Pulls in `ports/mobile/CMakeLists.txt` (`crexx_mobile_core` + `rxlean_lib`) into `libcrexxmobile.so` (16 KiB page-aligned for Android 15+) and exposes the thread-safe `CrexxMobileHost` API to Kotlin, packing cell snapshots into 4 `jint`s per cell (`codepoint`, `fg`, `bg`, `attrs`). |
| Bridge & ViewModel | `MobileVmBridge.kt`, `TerminalViewModel.kt` | Owns the native `CrexxMobileHost` handle across configuration changes (rotation), polls `generation` once per Choreographer frame, and snapshots cells only when output or run state changes. |
| ANSI Canvas | `AnsiConsoleView.kt` | Compose `Canvas` (`clipToBounds`) backed by Android `Paint` (`Typeface.MONOSPACE`): merges equal-colour background spans, batches same-style printable ASCII runs, centres fallback/wide glyphs across 1- or 2-cell spans (`ATTR_WIDE_TRAILER` skipped), draws light/double box-drawing (`U+2500..U+256C`) and block/shade elements (`U+2580..U+2593`) geometrically edge-to-edge, and renders the block cursor. |
| Input & Gestures | `MainActivity.kt`, `TerminalInputView.kt` | Single gesture recogniser mapping taps to 0-based `(col, row)` (`sendTap`), vertical drag to cell-unit scrollback / `rxconsole` wheel events (`sendWheel`), and two-finger pinch to font zoom (`7..32 sp`). `TerminalInputView` provides a `VISIBLE_PASSWORD | NO_SUGGESTIONS` `InputConnection` for soft keyboards alongside `dispatchKeyEvent` hardware key routing and a scrollable terminal accessory bar (`⌨`, `Esc`, `Tab`, `^C`, arrows, `Home`, `End`, `PgUp`, `PgDn`, `⏎`). |

## Loading custom `.rxbin` programs

Tap **Open** in the top bar to pick one or more `RXBIN 008` files via the system
document picker. Self-contained images linked with `rxlink -s ... library.rxbin`
can be selected individually; multi-module programs load in selection order. Tap
**Demo** at any time to return to the bundled `mobile_showcase` application.

## Known limitations

- Dynamic native plugins (`dlopen`), sockets, and multi-threaded channels are
  intentionally absent in the `rxlean` profile; programs can inspect
  `getenv("__CREXX_VM_CAPS")` / `getenv("__CREXX_VM_EXCLUDED_CAPS")` or catch
  `NOT_IMPLEMENTED`.
- **Stop** / `^C` interrupts are delivered at VM safe points (console output
  writes and `rxconsole.poll`). If a tight compute loop ignores a stop request
  during **Restart**, `TerminalViewModel` detaches and replaces the wedged host
  after a 1.5 s grace period so the UI stays responsive.
