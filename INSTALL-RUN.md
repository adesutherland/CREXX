# Installing and Running CREXX 1.0.0 Beta 3

This guide walks through installing cREXX (`crexx-1.0.0-beta.3` or the rolling `dev-snapshot`) on your laptop, running your first Rexx program, compiling standalone native executables, and adding optional native packages.

To write and run Rexx programs you only need the prebuilt core package for your machine — no Git checkout, C/C++ build environment, Python, or Node.js installation is required. (Packaging standalone native binaries with `-native` or `--forge` uses a local C compiler, covered under [Compiling to a native executable](#compiling-to-a-native-executable).)

## Choose a release channel and package format

cREXX publishes two binary channels on GitHub:

- **[Beta 3 (`v1.0.0-beta.3`)](https://github.com/adesutherland/CREXX/releases/tag/v1.0.0-beta.3):** fixed, versioned release packages (`CREXX-v1.0.0-beta.3-<platform>.*`) with signed macOS and Windows installers; see the [Beta 3 release notes](https://github.com/adesutherland/CREXX/blob/develop/docs/releases/v1.0.0-beta.3.md) for qualification scope and checksums.
- The **[Dev Snapshot](https://github.com/adesutherland/CREXX/releases/tag/dev-snapshot)** tracks qualified builds of `develop`. Look for `CREXX-dev-snapshot-<platform>` and check the Windows signing suffix below. SDK archives carry the exact source commit in their names.

Pick an **installer** when you want cREXX placed in a standard system folder and added to `PATH` automatically, or a **portable ZIP archive** when you want a self-contained folder in your home directory, CI workspace, or restricted machine without administrator rights:

| Platform | System installer | Portable archive | Notes |
| --- | --- | --- | --- |
| **Apple Silicon Mac** (`macos-arm64`) | `CREXX-<ver>-macos-arm64.pkg` (signed, notarised, stapled; installs to `/usr/local/crexx` + `/usr/local/bin`) | `CREXX-<ver>-macos-arm64.zip` (extracts `CREXX-macos-arm64/`) | Prefer `.pkg` for everyday laptop use. |
| **Intel Mac** (`macos-x86_64`) | `CREXX-<ver>-macos-x86_64.pkg` (signed, notarised, stapled; installs to `/usr/local/crexx` + `/usr/local/bin`) | `CREXX-<ver>-macos-x86_64.zip` (extracts `CREXX-macos-x86_64/`) | Use native `x86_64` tools on Intel Macs. |
| **Linux x64** (`linux-x64`) | `CREXX-dev-snapshot-linux-x64.deb` (prototype for Debian/Ubuntu on `dev-snapshot`, installs under `/opt/crexx` and `/usr/bin`) | `CREXX-<ver>-linux-x64.zip` (extracts `CREXX-linux-x64/`) | You can extract the ZIP in your home directory. Check the release notes for tested systems. |
| **Windows x64 (MSVC)** (`windows-x64`) | `CREXX-v1.0.0-beta.3-windows-x64-signed-setup.exe` (NSIS installer; `C:\Program Files\CREXX` + `PATH`) | `CREXX-v1.0.0-beta.3-windows-x64-signed.zip` (extracts `CREXX-windows-x64/`) | `dev-snapshot` publishes unsigned installers automatically and signed sets when maintainer-signed. |
| **Windows x64 (MinGW)** | Built from source | Built from source | Qualified in a dedicated Windows core QA gate across both VM engines; no separate MinGW binary download is published. See [Building the toolchain](https://github.com/adesutherland/CREXX/blob/develop/docs/books/crexx_programming_guide/Building_cRexx.md). |

Every core package places executables, standard bytecode libraries, plugins, and static native-packaging archives together in `bin/`, alongside `examples/`, `README.md`, `INSTALL-RUN.md`, `LICENSE`, `SECURITY.md`, `VERSION` (the exact build string reported by `--version`), and `BUILDINFO` (base version, channel, UTC timestamp, and source commit SHA).

## macOS (Apple Silicon and Intel)

Select `macos-arm64` on Apple Silicon (M-series) Macs or `macos-x86_64` on Intel Macs.

### Recommended `.pkg` installer

The `.pkg` installer is Developer ID signed, notarised, and stapled so Gatekeeper validates it offline. Double-click the downloaded `.pkg` in Finder and follow the macOS Installer prompts (entering an administrator password to install under `/usr/local/crexx` and link commands into `/usr/local/bin`), or install from Terminal:

```sh
sudo installer -pkg CREXX-v1.0.0-beta.3-macos-arm64.pkg -target /
```

To inspect the package signature before installing:

```sh
pkgutil --check-signature CREXX-v1.0.0-beta.3-macos-arm64.pkg
spctl --assess --type install --verbose=4 CREXX-v1.0.0-beta.3-macos-arm64.pkg
```

Open a new Terminal window and [verify the installation](#verifying-the-installation) in a folder you can write to. Keep your own programs outside the installer-managed directories.

### Portable ZIP archive

Unpack the ZIP with Finder or `ditto` (substituting `macos-x86_64` on Intel):

```sh
ditto -x -k CREXX-v1.0.0-beta.3-macos-arm64.zip "$HOME/CREXX"
cd "$HOME/CREXX/CREXX-macos-arm64"
```

Binaries inside the ZIP carry Developer ID signatures and undergo Apple notarisation during release packaging, though plain ZIP archives cannot carry a stapled ticket. You can verify the executable signature directly:

```sh
codesign --verify --strict --verbose=2 bin/crexx
codesign -dv --verbose=4 bin/crexx 2>&1 | egrep 'Authority|TeamIdentifier|Runtime'
```

*(Note: running `spctl --assess --type execute` against a bare command-line binary in `bin/` prints `"the code is valid but does not seem to be an app"` because `spctl` expects an `.app` bundle or `.pkg` installer; `codesign --verify` above is the right check for CLI binaries.)*

If macOS blocks the archive, check its source and signature and use the notarised installer for your Mac.

## Windows (x64)

### Signed NSIS installer (`setup.exe`)

For Beta 3 on Windows x64, download `CREXX-v1.0.0-beta.3-windows-x64-signed-setup.exe` (unsigned Beta 3 Windows ZIPs were retired in favour of the signed delivery set, whose hashes appear in the release notes). Running the installer places cREXX in `C:\Program Files\CREXX`, sets `CREXX_HOME` and `REXX_HOME`, adds `bin` to the machine `PATH`, and registers an uninstaller. Open a fresh Command Prompt or PowerShell window afterwards so the updated `PATH` is active.

On the rolling `dev-snapshot` release, automated builds publish `CREXX-dev-snapshot-windows-x64-unsigned-setup.exe` (which may trigger Windows SmartScreen prompts). Whenever `CREXX-dev-snapshot-windows-x64-signed-setup.exe` or `CREXX-dev-snapshot-windows-x64-signed.zip` is present for that snapshot commit, prefer the signed asset; each new snapshot push removes older signed assets so stale builds are never offered alongside a newer commit. Check `VERSION` and `BUILDINFO` after installing to confirm the commit SHA.

### Portable ZIP archive

Choose `CREXX-v1.0.0-beta.3-windows-x64-signed.zip` or the matching snapshot ZIP. Check the download against the release information, extract it into a folder you own and add its `bin` folder to your user `PATH`. You can also invoke `bin\crexx.exe` by full path.

## Linux (x64)

Extract `CREXX-v1.0.0-beta.3-linux-x64.zip` with a utility that preserves executable permissions, such as `unzip`. From the extracted directory, run `export PATH="$PWD/bin:$PATH"` to use the tools in the current shell.

On Debian and Ubuntu, `dev-snapshot` also offers a prototype `.deb` package that installs under `/opt/crexx` and symlinks commands into `/usr/bin`:

```sh
sudo apt install ./CREXX-dev-snapshot-linux-x64.deb
```

Use `sudo apt remove crexx` if you later want to uninstall the Debian package.

## Verifying the installation

Open a terminal in a writable folder. With the installed commands on your `PATH`, run `crexx --version`. Check the version against the release you chose. For a snapshot, check the commit in `BUILDINFO` too.

Save these two lines as `hello.crexx` in that folder.

```rexx
options levelb
say "hello CREXX world!"
```

Run the program with the following command.

```sh
crexx hello.crexx
```

You should see `hello CREXX world!`. Keep this file for the native packaging examples below.

The ZIP includes a longer example that also reads a stem variable. In the extracted archive directory, run the following command (on Windows, use `.\bin\crexx.exe examples\hello.crexx`).

```sh
bin/crexx examples/hello.crexx
```

Expected output:

```text
4711
hello CREXX world!
```

Add `-verbose1` through `-verbose4` to see which tools `crexx` invokes.

## Working with prebuilt tools

Once `bin/` is on your `PATH`, everyday Rexx development needs only your text editor and `crexx`:

```sh
crexx my-program.crexx
```

Edit your file, save, and rerun the command. `crexx` locates its standard libraries relative to its own installation (or `CREXX_HOME` when explicitly set) and operates completely offline with no cREXX source checkout or GitHub account.

For multi-file projects:

- Pass multiple sources together (`crexx main.crexx helpers.crexx --args "first arg"`) to compile and run in one step.
- Use `crexx main.crexx helpers.crexx --program my-app` (or `--library my-lib`) to maintain an incremental linked `.rxbin` image that recompiles only changed sources across parallel workers.
- On `develop` snapshots, pass a `.graph.build` or `.build` file (`crexx project.graph.build`) to run declarative Rexx build plans.

If you want to modify cREXX's own repository examples, documentation snippets, or standard libraries without compiling the C/C++ toolchain from scratch, clone `develop` and follow [Developer builds](https://github.com/adesutherland/CREXX/blob/develop/docs/qa-bootstrap.md#developer-builds).

## Compiling to a native executable

cREXX can package a Rexx program into a standalone native executable for your current operating system and CPU architecture. Doing so requires a local C compiler on your laptop:

- **Linux:** install your distribution's standard C toolchain (for example `sudo apt install build-essential`).
- **macOS:** install the Xcode Command Line Tools (running `clang --version` in Terminal prompts to install them if absent).
- **Windows:** use the MSYS2 MinGW-w64 GCC environment, or run inside the Visual Studio x64 Developer Command Prompt when working from an MSVC build or SDK whose CMake metadata records `cl.exe`.

### Portable C-packed executables (`-native`)

Available in Beta 3 and `develop`, `-native` links your program and any required `.rxbin` libraries through `rxlink`, generates C source via `rxcpack`, and links a native binary against the packaged static runtime archives in `bin/`:

```sh
crexx hello.crexx -native
```

You can also combine `-native` with incremental project mode (`crexx main.crexx helpers.crexx --program my-app -native`). By default, unreachable procedures are pruned (`--no-gc-procs` retains all procedures) and source debug metadata is stripped (`--no-strip` or `--link-keep-source` retains source and `TRACE` metadata).

### Ahead-of-time forged executables (`--forge` on `develop`)

On a development build, `--forge` uses the `rxvm_jit_orc` LLVM backend plugin to compile linked bytecode into native objects. It then links the program with the target runtime and standard library. Keep the plugin alongside the packaged tools. A message that `rxforge requires the rxvm_jit_orc LLVM backend plugin` means the build machine could not load the backend. Check that the package is complete or [build with LLVM support](https://github.com/adesutherland/CREXX/blob/develop/docs/books/crexx_programming_guide/Building_cRexx.md#requirements).

```sh
crexx hello.crexx --forge
```

Additional `--forge` options on `develop`:

- `--forge --lean` — links against the minimal single-threaded `librxlean_forge.a` runtime archive.
- `--forge --target=wasm32` or `--forge --target=wasi` — emits WebAssembly (`.js` host bundle or standalone `.wasm`) when a WASI/WebAssembly C toolchain is configured.
- `--program my-app --forge` — incrementally compiles explicit sources and publishes a forged executable (`-native` and `--forge` are mutually exclusive).

Test native executables and any native RXPA plugins on a clean target machine before redistributing them so platform-specific shared-library dependencies are confirmed.

### Nano-Forge on `develop`

For a self-contained linked program, the C90 backend works without LLVM.
Use the C toolchain for your download on the build machine. On Windows use
the matching developer command prompt and give the executable an `.exe` suffix.

```sh
rxforge --runtime=rxnano --target=c90 -s --no-stdlib -o hello hello.rxbin
```

An output name ending in `.c` requests C source only. Keep
`include/rxnano_forge_rt.h` and the RXNano static library in `bin/` with
the installation. Both Core and the SDK provide these build inputs.

## Optional llama.rexx plugin

The optional `llama.rexx` add-on provides local embeddings and LLM generation without requiring a local C/C++ compiler, `llama.cpp` build, or SDK.

Download the `llama.rexx` archive matching your **exact** core release (or `dev-snapshot` commit) and platform:

| Platform | Available `llama.rexx` backend variants |
| --- | --- |
| **Linux x64** | `vulkan` or `cuda` |
| **Apple Silicon Mac** (`macos-arm64`) | `metal` |
| **Intel Mac** (`macos-x86_64`) | `cpu` (Intel Metal is not supported) |
| **Windows x64** (`windows-x64`) | `vulkan` or `cuda` (both pair with the single MSVC `rxbvm` core; pick signed plugin installers/ZIPs from the same signed delivery set as the core) |

Every backend archive also includes CPU execution support; GPU acceleration requires a compatible local graphics driver. Beta 3 publishes all six platform/backend combinations, while automated `dev-snapshot` builds publish `vulkan`, `metal`, and `cpu` (`cuda` runs as an additional release lane; maintainer Windows snapshot signing follows [the llama installation guide](https://github.com/adesutherland/CREXX/blob/develop/lib/plugins/llama/installation.md#maintainer-signing-of-split-windows-packages)).

- **With a portable core ZIP:** extract the core ZIP and the matching `llama.rexx` ZIP into the same parent folder; both unpack into `CREXX-<platform>/` and merge `bin/rxllama.rxplugin`, `bin/providers/`, and `share/crexx/llama/` cleanly.
- **With a system installer (`.pkg`, `.deb`, or `setup.exe`):** extract the `llama.rexx` ZIP into a temporary folder and copy the contents of its `CREXX-<platform>/` directory (`bin/` and `share/`) into your installed cREXX root. Keep `bin/rxllama.rxplugin` and `bin/providers/` together, install only one backend variant at a time, and download a supported `.gguf` model file separately.

## Installed SDK snapshots

Downstream C/C++ applications and external RXPA plugin projects on Windows x64, Apple Silicon, or Intel Mac can build against a pinned SDK archive from the `dev-snapshot` release without compiling cREXX themselves:

1. Download `CREXX-sdk-<full-source-SHA>-<platform>.zip` (never substitute the moving `CREXX-dev-snapshot-<platform>.zip` runtime archive).
2. Verify both the full commit SHA and the SHA-256 digest printed in the release checksum block, and confirm after extraction that `BUILDINFO`, `core-package.json`, and `sdk-package.json` report that exact commit and platform.
3. Point CMake at the extracted `CREXX-sdk-<platform>` directory (relocation into paths containing spaces is tested during packaging):

```sh
cmake -S my-application -B my-application-build \
  -DCMAKE_PREFIX_PATH="/path with spaces/CREXX-sdk-macos-arm64"
```

`find_package(CREXX CONFIG REQUIRED)` resolves the installed CMake exports, public RXPA headers, native tools, and dynamic/static SQLite and vector providers.

The SDK archive is intentionally `llama.rexx`-free. If your downstream application uses `llama.rexx`, verify the matching `llama.rexx` archive digest and confirm its `llama-package.json` matches the SDK's commit SHA, platform, and toolchain before overlaying its `bin/` and `share/` directories into the SDK prefix. (Qualified RAG reference runs use Metal on Apple Silicon and CPU on Intel Mac; downstream CPU fallback inside a Windows Vulkan archive requires its own consumer check.)

## Experimental mainframe PoC packages

For VM/370 CMS, MVS/TSO, and managed PDOS evaluation, download [CREXX-v1.0.0-beta.3-mainframe.zip](https://github.com/adesutherland/CREXX/releases/download/v1.0.0-beta.3/CREXX-v1.0.0-beta.3-mainframe.zip) and verify its [SHA-256 checksum](https://github.com/adesutherland/CREXX/releases/download/v1.0.0-beta.3/CREXX-v1.0.0-beta.3-mainframe.zip.sha256).

The archive provides six bounded proof-of-concept profiles — `cms24`, `cms31`, `tso24`, `tso31`, `tso64-any`, and `tso64-high` — together with `INSTALL.md`, `README-OPERATIONS.md`, and `README-QUALIFICATION.md`. Read those three guides before transferring files: CMS requires a record-aware `VMFPLC2` tape prepared via the host recipe in `README-OPERATIONS.md`, and TSO profiles install from their supplied `XMIT` members. Modern z/OS `HIGH`, `CMS64`, and `MVS 3.8J` remain outside current qualification.
