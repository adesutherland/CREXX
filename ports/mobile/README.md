# cREXX Mobile (`RXMOBILE-01` & `RXMOBILE-02`)

Android and iOS ports of the cREXX interpreter built on **`rxlean`** (the
compact, static-only `RXBIN 008` VM in [`../single-threaded`](../single-threaded))
with **all 6 runtime capability bands enabled** (`CORE DECIMAL FS_IO NET_TLS
CONCURRENCY REFLECTION CLOCK`, `absent : none`), native ANSI console views, and
a bundled touch-aware Level G showcase REXX app.

| Component | Path | Verification |
| --- | --- | --- |
| Shared C core | [`common/`](common), [`CMakeLists.txt`](CMakeLists.txt) | Host unit & integration CTests (`crexx_mobile_ansi_term`, `crexx_mobile_host` — 2/2 PASS, including concurrent multi-host `pthread` isolation). |
| Showcase REXX app | [`apps/mobile_showcase.crexx`](apps/mobile_showcase.crexx) | Identical `RXBIN 008` image verified on desktop `rxbvm`, headless runner, iOS Simulator, and Android Emulator (13/13 self-tests covering reflection, TCP loopback, native OS TLS, and 4-thread `DO PARALLEL` + interactive `rxconsole`). |
| Android app | [`android/`](android), [`android/README.md`](android/README.md) | Jetpack Compose + JNI (`arm64-v8a`, `x86_64`) + `javax.net.ssl.SSLSocket` TLS + `pthread` worker pools, verified end-to-end on `crexx35` (Android 15 / API 35) Emulator with `CheckJNI` clean. |
| iOS app | [`ios/`](ios), [`ios/README.md`](ios/README.md) | SwiftUI + `CrexxMobileCore.xcframework` (`iphoneos` `arm64`, `iphonesimulator` `arm64` + `x86_64`) + Apple `Network.framework` TLS + `pthread` worker pools, verified end-to-end on `iPhone 17` (iOS 26.4) Simulator. |

## Shared core (`common/`)

1. **ANSI terminal engine** ([`common/include/crexx_ansi_term.h`](common/include/crexx_ansi_term.h), [`common/crexx_ansi_term.c`](common/crexx_ansi_term.c)):
   Portable C99 UTF-8 + VT100/xterm cell model with pre-resolved `0xRRGGBBAA`
   colours (16-colour, 256-colour cube/greyscale, 24-bit TrueColor), SGR styles
   (bold, dim, italic, underline, inverse, strikethrough, hidden), double-width
   CJK/emoji cell pairs (`WIDE` / `WIDE_TRAILER`), `?1049h`/`?1049l` alternate
   screen, 2,000-line scrollback ring, DECSTBM scroll regions, OSC `0`/`2`
   window title, and bell counter.
2. **Dedicated-thread VM host** ([`common/include/crexx_mobile_host.h`](common/include/crexx_mobile_host.h), [`common/crexx_mobile_host.c`](common/crexx_mobile_host.c)):
   Runs `rxlean_lib` on a dedicated 16 MiB stack `pthread` (UI threads never
   enter the single-owner VM directly), captures `SAY`/`stdout`/`stderr` via
   `rxvml_set_context_output_writer()`, provides local-echo `stdin` pipe line
   editing for `LINEIN`/`PULL`, and exposes a lock-protected generation counter,
   cell snapshot API, 512-slot event queue, safe-point `HALT` interrupt, and
   `reset()` reuse.
3. **Static `rxconsole` provider & full capability closure** ([`common/crexx_mobile_rxconsole.c`](common/crexx_mobile_rxconsole.c), [`CMakeLists.txt`](CMakeLists.txt)):
   Implements the exact 7-callable `rxconsole` contract (`open`, `close`,
   `modes`, `size`, `capabilities`, `write`, `poll`) statically via
   `rxpa_addfunc_for_plugin("rxconsole", ...)` with zero `dlopen`, and enables:
   - **`REFLECTION`** (`METALOAD*`, unlocking `sourceinfo()`, `symbol()`, `value()`, and `TRACE`);
   - **`NET_TLS`** (`SOCK*` TCP sockets plus zero-OpenSSL native OS TLS — Apple `Network.framework` on macOS/iOS and JNI `javax.net.ssl.SSLSocket` with RFC 6125 HTTPS endpoint identification on Android);
   - **`CONCURRENCY`** (in-process `pthread` worker channels `CHAN*` — `.taskpool.local` / `DO PARALLEL` and `ByteEndpoint`, with 8 MiB worker thread stacks and inherited context output writers, while keeping `CREXX_VM_NO_PROCESS_SPAWN=1` and `CREXX_VM_STATIC_ONLY=1` for 100% App Store / Play Store compliance).
4. **Embedded showcase** ([`apps/mobile_showcase.crexx`](apps/mobile_showcase.crexx)):
   Compiled by the host `rxc -> rxas -> rxlink` toolchain (linked with
   `library.rxbin` and `classlib.rxbin`, preserving reflection metadata) into a
   standalone `RXBIN 008` image (`crexx_mobile_demo.rxbin`) and packed as a C
   byte array (`crexx_mobile_demo_blob.h`).

## Host build & headless verification

```sh
# 1. Build the host toolchain & runtime libraries first:
cmake --build cmake-build-release --target rxc rxas rxlink library classlib console

# 2. Configure, build, and test the mobile core on the host:
cmake -S ports/mobile -B cmake-build-mobile -G Ninja
cmake --build cmake-build-mobile
ctest --test-dir cmake-build-mobile --output-on-failure

# 3. Render the embedded showcase headlessly in batch mode:
./cmake-build-mobile/crexx_mobile_headless -- --batch
```

## Building the mobile apps

- **Android:** see [`android/README.md`](android/README.md) (`cd ports/mobile/android && JAVA_HOME=/opt/homebrew/opt/openjdk@21 ANDROID_HOME=/opt/homebrew/share/android-commandlinetools ./gradlew :app:assembleDebug`).
- **iOS:** see [`ios/README.md`](ios/README.md) (`cd ports/mobile/ios && ./build-core-xcframework.sh && xcodegen generate && xcodebuild -project CrexxMobile.xcodeproj -scheme CrexxMobile -sdk iphonesimulator -destination 'platform=iOS Simulator,name=iPhone 17' -derivedDataPath build/DerivedData CODE_SIGNING_ALLOWED=NO build`).

## Notes & limitations

- Stop / `^C` interrupts are delivered at VM safe points (output writes and
  `rxconsole.poll`). A tight loop with neither output nor console polling cannot
  be preempted; restarting from the UI abandons the wedged host thread after a
  short grace timeout so the app remains responsive.
