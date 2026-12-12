# Exporting an RXPA provider contract

`rxpa-contract` is a native SDK tool. It loads a host-compatible provider,
obtains its declarations through the RXPA registration callbacks and writes
either RXAS 1.0 text or a declaration-only RXBIN 008 module. Its build
requires binutils and the host dynamic loader. The registration context
supplies the five declaration callbacks. Plugin initialization must restrict
itself to registration. Runtime attribute services are null, and the
exporter never invokes registered procedures or creates provider sessions.

```sh
rxpa-contract --rxas ./rxfs.rxplugin
rxpa-contract --rxas --provider rxfs ./rxfs.rxplugin -o rxfs.rxas
rxpa-contract --rxbin ./rxfs.rxplugin -o contracts/rxfs.rxbin
```

Create the output directory before running the CLI. `--rxas` writes to stdout
unless given `-o`. `--rxbin` requires an output path. The module and every
required provider record use the explicit provider ID, otherwise the V2 or
V1 manifest ID, otherwise the plugin filename stem. Input, validation and
write failures produce a diagnostic on stderr and a nonzero exit status.
An output file is replaced only after the complete contract is written.

A declaration module has zero globals and instructions. Its external
procedure records carry the registered names, options, result and arguments.
It also records classes, interfaces, implements relationships and declared
members. The exporter accepts a layout attribute registered with
`ADDMEMBER(owner, "attribute", member, type, "1")`. The last argument is the
decimal layout slot. This spelling describes a contract export. The legacy
direct plugin importer has its own set of member kinds. Types, callable
signatures, class headers and attribute mappings use the binutils contract
reader. An all-whitespace argument list represents zero arguments.

## CMake and installed packages

In a native build, `add_dynamic_plugin_target` exports the image into a
`contracts` subdirectory of the plugin output directory. Production builds
normally produce `bin/contracts/<provider-id>.rxbin`. Alternate implementations
can use separate plugin output directories for the same ID.
`add_rxpa_provider_package(... INSTALL)` installs the image under
`bin/contracts`. Give that directory to a compiler that consumes declaration
modules. Keep it separate from the runtime plugin import directory.
Negative fixtures with deliberately invalid registrations can specify
`NO_CONTRACT` on `add_dynamic_plugin_target`.

## Static providers and cross-compilation

Build the provider's registration source in a **host** CMake project using
the host cREXX SDK. Supply the provider source and its declaration-time
include directories. For example, this project exports the filesystem
provider's table when `RXFS_SOURCE` names its source file.

```cmake
cmake_minimum_required(VERSION 3.24)
project(host_contract C)
find_package(CREXX CONFIG REQUIRED)
add_rxpa_decl_contract_target(fs_declarations rxfs "${RXFS_SOURCE}")
```

```sh
cmake -S host-contract -B host-build -DCMAKE_PREFIX_PATH=/path/to/host/sdk \
    -DRXFS_SOURCE=/path/to/rxfs.c
cmake --build host-build --target fs_declarations
```

The helper compiles a static `DECL_ONLY` registration table and links it into
a small host adapter. `fs_declarations_table` accepts normal CMake include
directories and declaration-time compile definitions. Use `#ifndef DECL_ONLY`
around implementation-only headers, bodies and setup. The registration
macros discard procedure addresses and omit optional capability/session
manifests in the table. The host exporter produces
`host-build/fs_declarations/contracts/rxfs.rxbin` with a single-configuration
generator. The adapter next to `contracts/` also accepts the normal
`rxpa-contract --rxas` export. Copy the resulting RXBIN into the target
package's `bin/contracts/`. A cross-configured target build skips the native
post-build exporter.
