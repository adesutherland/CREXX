# cREXX Mobile (`RXMOBILE-01`, work in progress)

The cREXX interpreter for Android and iOS, built on **`rxlean`** (the
single-threaded VM in `../single-threaded`). It renders output in a native ANSI
console view and bundles a showcase REXX app.

| Part | Path | Status |
| --- | --- | --- |
| Shared C core | [`common/`](common), [`CMakeLists.txt`](CMakeLists.txt) | **Built and tested on the macOS host** (`ctest` 2/2). |
| Showcase app | [`apps/mobile_showcase.crexx`](apps/mobile_showcase.crexx) | Runs on desktop `rxbvm` and under the mobile host (9/9 self-tests). |
| Android app | [`android/`](android) | `./gradlew :app:assembleDebug` builds a 12 MB APK (arm64-v8a, x86_64). **Not yet run on an emulator or device.** |
| iOS app | [`ios/`](ios) | `build-core-xcframework.sh` builds the xcframework. The Swift code typechecks, but the app build is **not yet verified** (see below). |

## Shared core

`common/` contains four parts:

- **ANSI terminal engine:** C99 UTF-8 VT/xterm model with 16, 256 and 24-bit colour, wide glyphs, alternate screen, scrollback, scroll regions and an OSC title.
- **VM host:** runs the VM on a dedicated thread. Provides `LINEIN` line mode with local echo, input queue, resize, Stop and restart.
- **Static `rxconsole` provider:** the same seven callables, descriptors and return codes as `lib/plugins/console`. A REXX program compiled against the desktop provider therefore runs unchanged on a phone. The provider uses no `dlopen`, so it is App Store compatible.
- **Embedded showcase:** the showcase app is compiled into the library.

The API is in [`common/include/crexx_mobile_host.h`](common/include/crexx_mobile_host.h)
and [`common/include/crexx_ansi_term.h`](common/include/crexx_ansi_term.h).

```sh
# Build the host SDK first. Its rxc/rxas/rxlink compile the showcase.
cmake --build cmake-build-release --target rxc rxas rxlink library console
cmake -S ports/mobile -B cmake-build-mobile -G Ninja
cmake --build cmake-build-mobile && ctest --test-dir cmake-build-mobile
./cmake-build-mobile/crexx_mobile_headless -- --batch   # print the rendered screen
```

## Building the apps

- **Android:** run `cd ports/mobile/android && ./gradlew :app:assembleDebug`. This needs JDK 21 (`JAVA_HOME=/opt/homebrew/opt/openjdk@21`) and `ANDROID_HOME` pointing to an SDK with NDK 28.2 and CMake 3.31.6.
- **iOS:** run `cd ports/mobile/ios && ./build-core-xcframework.sh && xcodegen generate`, then build the `CrexxMobile` scheme. See [`ios/README.md`](ios/README.md).

## Open items

- **Android:** install the APK on the `crexx35` AVD, drive the showcase (name prompt, then the Decimal and Quit taps), check logcat, take screenshots, and write `android/README.md`.
- **iOS:** the first `xcodebuild` failed with "Cycle inside CrexxMobile". The fix (moving the xcframework build from a target script phase to a scheme pre-action) is written but not rebuilt. After that: simulator install, a `-CrexxAutoDrive` run, and screenshots.
- **Stop requests:** a program is stopped at safe points only: an output write or an `rxconsole.poll`. A tight loop that never writes or polls cannot be interrupted.
