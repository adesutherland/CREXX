# Release 1 distribution and source tree review

**Proposed for Adrian’s review.** The paths below describe the intended release.
Existing package paths and supported commands remain in force until migration.

## What a user downloads

**Core** should let someone put one directory on `PATH`, compile and run a
program, try the examples and use `crexx -native` with the documented host
toolchain. **SDK** should contain that same Core plus the files needed to
embed cREXX or develop a native extension. Keep the current platform offerings.

Build one install tree per platform. Use the same Core files for the archive,
installer and SDK. Reuse portable bytecode and examples from Mac ARM. The VM,
bootstrap and other manually versioned build packages remain CI inputs.

```text
<prefix>/
  README.md  INSTALL-RUN.md  LICENSE  SECURITY.md  VERSION  BUILDINFO
  bin/                         public commands, rxvm alias, loader companions
  lib/crexx/
    *.rxbin                    standard libraries and tool bytecode
    contracts/                 compiler and library interfaces
    providers/                 native plugins, metadata and paired archives
    native/                    VM archives and native packaging inputs
    tools/                     private executable helpers
  share/crexx/
    messages/  rxpp/  ui/      diagnostics, supplied macros and UI assets
    licenses/                  third-party notices
  examples/<category>/<name>/  copyable projects with instructions and data
  include/                     SDK headers
  lib/cmake/CREXX/             SDK CMake package and exported targets
  lib/crexxsaa.lib             SDK import library where applicable
```

Keep loader dependencies such as `libcrexxsaa.so` and Windows DLLs beside their
executables. Keep native packaging archives in Core. Preserve current paths
and compatibility names until their consumers pass from a relocated package.
The compiler bootstrap and manual legacy compiler stay out of the user workflow.
Keep `rxas-boot` for its editor caller and `rxbuild-legacy` for existing build files.

Component owners declare their shipped files and public commands through
[install rules](../../../cmake/CrexxInstall.cmake). Use those declarations for
[distribution staging](../../../cmake/distribution/CMakeLists.txt), installer
links, signing and [SDK paths](../../../cmake/CREXXConfig.cmake.in).
Include `lib/crexx` in Core before moving anything there. The SDK adds only its
development files. Use the [component catalogue](component-catalogue/README.md)
for product scope. Keep research, test fixtures and scratch output out of staging.

For a new library, install its portable bytecode once per distribution, add a
provider only where it has native code, and put its data under
`share/crexx/<name>/`. A mixed library follows both rules. Reject conflicting
module names, provider IDs and destination paths during staging. Keep opt-in
components outside Core unless the catalogue changes their delivery status.

Each example should work from a writable copy of its folder with Core on
`PATH`. Include the graph, macros and data it uses, plus the expected result.
Identify optional services or hardware in the example index. Keep user projects
and third-party additions outside the install prefix so upgrades and uninstall
leave them alone.

## How tools find files

Select one prefix from the driver’s explicit `CREXX_HOME` or the real executable
behind a command link. Select the layout once for that prefix, for example by
a field in `BUILDINFO`. Keep flat `bin` support for older installs and build trees.
Report a missing required file in the selected layout. Never silently borrow
it from another installation. Document replacements for direct `bin/*.rxbin` paths.

| Consumer | Proposed rule |
| --- | --- |
| [Compiler](../../books/crexx_programming_guide/rxc.md#import-search-roots) | Search the source directory, then `-s` roots. For each binary kind use explicit `-i` roots before installed roots. Preserve the order of bytecode, opt-in RXAS, then plugin declarations. Suppress implicit installation roots with `--no-exe-import`. |
| [VM](../../ai-context/RXVM_INTERPRETER.md) | Honour explicit files and already loaded, linked or embedded modules. Resolve only outstanding autoload names in `-l` roots, using the current directory when no location is set. Let the driver supply installed libraries explicitly. Preserve `--no-autoload`. |
| Native providers | Keep static providers first, then application-local `providers/`, `--provider-path`, `CREXX_PROVIDER_PATH`, then the selected install’s providers. Keep native lookup separate from general import and example directories. Check RXNano separately before changing its current path handling. |
| RXPP | Preserve explicit macro libraries and relative includes. Change only the supplied macro location. |

## Implementation order and acceptance

1. **Restore public commands in the current layout.** The [Mac](../../../scripts/package-macos-pkg.sh)
   and [Debian](../../../scripts/package-linux-deb.sh) installers enumerate regular
   executable files and miss the `rxvm` symlink. Declare public names including
   `rxvm` and the documented `rxbvm_audit` profiler. From outside the checkout,
   verify the installed public links against the supported commands and run
   `rxvm -v` through the public path with no other cREXX on `PATH`.
2. **Make examples complete in place.** Replace the [suffix filter](../../../examples/CMakeLists.txt)
   with component-owned inputs. Include `erexx_assert.graph.build`, `channelclass.rxpm`,
   `channelfield.rxpm`, the SQLite dictionary graph and its macro. Run their documented
   commands from copies with a read-only installation and compare expected output.
3. **Prove relocation before switching paths.** Update the driver, importers,
   VMs, SDK, staging and signing together. Test a prefix containing spaces, two
   conflicting installs, explicit overrides, disabled searches and missing files.
   Exercise B, C and G compilation through execution, RXPP, RXEXPAND, dynamic
   providers and an external SDK `find_package` consumer on supported platforms.
4. **Move native support last.** Build and run a relocated `crexx -native`
   consumer with a static provider. Remove and restore its archive in a test copy
   to prove which file was used. Verify archive and installer parity, signatures,
   clean install, upgrade and uninstall, including preservation of user files.

## Source housekeeping decisions

| Disposition | Scope and prerequisite |
| --- | --- |
| Remove after approval | Under `docs/books/`, remove `boilerplate/series.tex~`, `crexx_programming_guide/.DS_Store`, `crexx_programming_guide/examples/hellodate.rexx~` and `crexx_vm_spec/charts/register.mmd~`. The uncalled `lib/plugins/fpool/CMakeLists.txt` names missing sources. `lib/plugins/testrx/strings.md` duplicates `lib/plugins/strings/strings.md`. Update catalogue references and check source hygiene. |
| Regenerate first | Check the tracked eREXX `.build` output for `erexx_assert` and SQLite’s `data_dictionary_trading.rxas` and `sqlite_address_demo.rxas`. Remove reproducible outputs only. Guard example build directories in the existing hygiene check. Preserve handwritten RXAS and test oracles. |
| Separate a demo from its test | Move the maintained `command_xmas_demo.rxpp` fixture with its RXPP test registration before moving the rest of `tools/command-poc` to examples. Remove checkout-specific paths and update both guides. |
| Review JIT retirement with the VM owner | Production lives in `interpreter/jit`. Preserve unique controls, the SOM licence and Level L references from `research/rxvm-jit`. Retire the obsolete `CREXX_RXVM_JIT_TEST` instructions and [isolation exemption](../../../cmake/CrexxProductionIsolation.cmake). Verify ordinary build, QA and install with research absent before deleting superseded files. |
| Correct ownership and retain coverage | Point the [source map](../../DOCS_MAP.md#source-ownership) and research compiler README to `langtools/compilers` for production. Preserve the Windows installer, registry and uninstall checks before retiring older packaging scripts. |

Retain active VM work, Level L plans and controls, NetRexx, ooRexx, the pipes
proposal, the dormant `research/rxc` overlay and the optional legacy compiler
with its generators. Keep the standalone Franz Lotto kit intact.
